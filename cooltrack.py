"""COOLTRACK edge gateway. Run on Raspberry Pi with Python 3."""
import argparse, csv, json, math, queue, threading, time, glob
from collections import deque
from datetime import datetime
from pathlib import Path
import numpy as np
import serial
from flask import Flask, jsonify, render_template, request, send_file

ROOT = Path(__file__).resolve().parent
LOG = ROOT / 'data' / 'measurements_v2.0.csv'
FIELDS = ['received_at','seq','uptime_ms','t1','h1','t2','h2','valid1','valid2','delta_t','delta_h','pred_t1','pred_t2','forecast_error','model_samples','alert','firmware','fsm']
app = Flask(__name__)
lock = threading.Lock()
stop = threading.Event()
inbox = queue.Queue(maxsize=100)
ready = threading.Semaphore(0)
history = deque(maxlen=240)
state = dict(connection='Starting', received=0, malformed=0, dropped=0, processed=0, log_errors=0, last_rx=None, port='', model='Collecting training data', alert='Waiting', threshold=1.0, mae=None, train_samples=0, inference_ms=None)

def update(**kw):
    with lock: state.update(kw)

def bump(key):
    with lock: state[key] += 1

def parse(line):
    d = json.loads(line)
    if not isinstance(d, dict) or d.get('device') != 'COOLTRACK': raise ValueError('device')
    for key in ('seq','uptime_ms'):
        if type(d.get(key)) is not int or d[key] < 0: raise ValueError(key)
    for i in (1,2):
        valid = d.get(f'valid{i}')
        if type(valid) is not bool: raise ValueError('valid flag')
        for k,lo,hi in ((f't{i}',-40,85),(f'h{i}',0,100)):
            v=d.get(k)
            if valid and (type(v) not in (int,float) or not math.isfinite(v) or not lo <= v <= hi): raise ValueError(k)
            if not valid: d[k]=None
    firmware=d.get('firmware','1.0')
    fsm=d.get('fsm','UNKNOWN')
    if firmware not in ('1.0','2.0') or fsm not in ('STARTING','MONITORING','DEGRADED','RECOVERING','STALE','UNKNOWN'): raise ValueError('firmware/FSM')
    if firmware=='2.0' and fsm=='UNKNOWN': raise ValueError('missing FSM')
    d.update(firmware=firmware,fsm=fsm)
    return d

def receiver(port):
    while not stop.is_set():
        try:
            path = port or next(iter(sorted(glob.glob('/dev/serial/by-id/*Espressif*'))), '/dev/ttyACM0')
            update(connection='Connecting',port=path)
            with serial.Serial(path,115200,timeout=1) as ser:
                update(connection='Connected')
                buf=bytearray()
                while not stop.is_set():
                    chunk=ser.read(ser.in_waiting or 1)
                    if not chunk: continue
                    buf.extend(chunk)
                    while b'\n' in buf:
                        raw,_,rest=buf.partition(b'\n'); buf=bytearray(rest)
                        try: d=parse(raw.decode('utf-8'))
                        except (ValueError,UnicodeError): bump('malformed'); continue
                        d['received_at']=datetime.now().astimezone().isoformat(timespec='seconds')
                        with lock: state['received']+=1; state['last_rx']=time.time()
                        try: inbox.put_nowait(d); ready.release()
                        except queue.Full: bump('dropped')
                    if len(buf)>4096: buf.clear(); bump('malformed')
        except (serial.SerialException,OSError) as exc:
            update(connection='Reconnecting: '+str(exc)); stop.wait(2)

class Forecast:
    """Ridge regression on actual consecutive sensor readings; next-sample forecast."""
    def __init__(self):
        self.pairs=deque(maxlen=300); self.prev=None; self.pred=None; self.errors=deque(maxlen=100)
    def step(self,d):
        valid=d['valid1'] and d['valid2']
        x=np.array([d[k] for k in ('t1','h1','t2','h2')],dtype=float) if valid else None
        contiguous=self.prev is not None and d['seq']==self.prev[0]+1 and 2000<=d['uptime_ms']-self.prev[1]<=4000
        err=None
        if x is not None and contiguous:
            if self.pred is not None:
                err=float(np.mean(np.abs(x[[0,2]]-self.pred))); self.errors.append(err)
            self.pairs.append((self.prev[2],x[[0,2]]))
        self.prev=(d['seq'],d['uptime_ms'],x) if x is not None else None
        self.pred=None
        if x is not None and len(self.pairs)>=20:
            start=time.perf_counter()
            X=np.array([p[0] for p in self.pairs]); Y=np.array([p[1] for p in self.pairs])
            mean=X.mean(axis=0); scale=np.maximum(X.std(axis=0),0.05)
            A=np.column_stack((np.ones(len(X)),(X-mean)/scale))
            reg=np.diag([0.,1.,1.,1.,1.]); w=np.linalg.solve(A.T@A+reg,A.T@Y)
            self.pred=np.r_[1.,(x-mean)/scale]@w
            update(model='Ridge regression active',train_samples=len(X),inference_ms=round((time.perf_counter()-start)*1000,3),mae=round(float(np.mean(self.errors)),4) if self.errors else None)
        else: update(model='Collecting training data' if valid else 'Sensor data invalid',train_samples=len(self.pairs),inference_ms=None)
        return self.pred,err

def processor():
    model=Forecast()
    LOG.parent.mkdir(exist_ok=True)
    while not stop.is_set():
        if not ready.acquire(timeout=1): continue
        d=inbox.get_nowait()
        pred,err=model.step(d)
        both=d['valid1'] and d['valid2']
        d.update(delta_t=round(abs(d['t1']-d['t2']),2) if both else None,delta_h=round(abs(d['h1']-d['h2']),2) if both else None,pred_t1=round(float(pred[0]),3) if pred is not None else None,pred_t2=round(float(pred[1]),3) if pred is not None else None,forecast_error=round(err,4) if err is not None else None,model_samples=len(model.pairs))
        with lock:
            threshold=state['threshold']
        d['alert']='Sensor error' if not both else ('Forecast imbalance' if pred is not None and abs(pred[0]-pred[1])>=threshold else ('Measured imbalance' if d['delta_t']>=threshold else 'Monitoring'))
        try:
            new=not LOG.exists() or LOG.stat().st_size==0
            with LOG.open('a',newline='') as f:
                writer=csv.DictWriter(f,fieldnames=FIELDS,extrasaction='ignore')
                if new: writer.writeheader()
                writer.writerow(d)
        except OSError: bump('log_errors')
        with lock:
            history.append(d); state['processed']+=1; state['alert']=d['alert']
        print(f"[Sample {d['seq']}] T1={d['t1']} T2={d['t2']} | {d['alert']} | FW={d['firmware']} FSM={d['fsm']} | training pairs={len(model.pairs)}",flush=True)

@app.route('/')
def index(): return render_template('index.html')
@app.route('/api/status')
def status():
    with lock: s=dict(state); rows=list(history)
    s['stale']=s['last_rx'] is None or time.time()-s['last_rx']>10
    s['queue_size']=inbox.qsize(); s['latest']=rows[-1] if rows else None
    return jsonify(s)
@app.route('/api/history')
def get_history():
    with lock: return jsonify(list(history))
@app.route('/api/config',methods=['POST'])
def config():
    try:
        v=float(request.get_json()['threshold'])
        if not math.isfinite(v) or not 0.1<=v<=10: raise ValueError()
    except (TypeError,ValueError,KeyError): return jsonify(error='Threshold must be 0.1–10 C'),400
    update(threshold=v); return jsonify(threshold=v)
@app.route('/download')
def download():
    if not LOG.exists(): return 'No samples yet',404
    return send_file(LOG,as_attachment=True)

def main():
    p=argparse.ArgumentParser(); p.add_argument('--serial'); p.add_argument('--port',type=int,default=5000); a=p.parse_args()
    for target,args in ((receiver,(a.serial,)),(processor,())): threading.Thread(target=target,args=args,daemon=True).start()
    try: app.run(host='0.0.0.0',port=a.port,debug=False,use_reloader=False,threaded=True)
    finally: stop.set()
if __name__=='__main__': main()
