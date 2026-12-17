"""Loopback-only Wi-Fi sensing dashboard. No measurements written to disk."""
import json, math, statistics, threading, time, sys
from pathlib import Path
from collections import deque
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import serial
from serial.tools import list_ports


def detect():
    devices=[p.device for p in list_ports.comports() if (p.vid,p.pid)==(0x1a86,0x7523)]
    if len(devices)==1: return devices[0]
    if len(devices)>1: raise OSError("Multiple adapters, specify port")
    raise OSError("Waiting for CH340")


PORT = sys.argv[1] if len(sys.argv)>1 else None
page = Path(__file__).with_name('index.html')
lock = threading.Lock()
clock = time.monotonic

class Monitor:
    def __init__(self):
        self.rows = deque(maxlen=1500)
        self.radio = deque(maxlen=30)
        self.recent = deque()
        self.mode = ''
        self.status = 'Waiting for USB'
        self.csi = deque()
        self.limit = None
        self.cal = []
        self.hold = 0
        self.duration = 8

    def calibrate(self, duration=8):
        self.duration = duration
        self.limit = None
        self.cal.clear()
        self.hold = 0
        self.rows.clear()
        self.recent.clear()

    def feed(self, line, now):
        if line == 'SEARCH':
            self.__init__()
            self.status = 'Finding signal'
            return
        if line.startswith('A,'):
            try:
                fields = [int(x) for x in line.split(',')[1:]]
            except ValueError:
                return
            if (len(fields) != 55 or not 1 <= fields[2] <= 14
                    or not 1000 <= fields[1] < 3000
                    or sum(fields[23:39]) != fields[5] + fields[6]):
                return
            self.radio.append((now, fields))
            return
        kind, *data = line.split(',')
        if (kind,len(data)) not in [('R',2),('C',50)]: return
        rssi,ch,*amps = map(int,data)
        if not (-110<=rssi<=0 and 1<=ch<=14): return
        if amps:
            if min(amps)<0 or max(amps)>255 or not sum(amps): return
            # Normalize each frame to reduce receiver gain changes.
            scale = 48/sum(amps)
            amps = [round(a*scale,3) for a in amps]
            self.csi.append(now)
        while self.csi and self.csi[0]<now-3: self.csi.popleft()
        if self.mode=='CSI' and self.csi and now-self.csi[-1]<1.5:
            if not amps: return
        elif amps and len(self.csi)<12: return
        mode = 'CSI' if amps else 'RSSI'
        # Keep a baseline through short gaps on the same channel.
        # The motion window still expires independently.
        if (mode != self.mode or ch != getattr(self, "channel", None)
                or (self.rows and now - self.rows[-1][0] >= 10)):
            self.calibrate()
        self.mode=mode
        self.channel=ch
        self.status='Live'
        self.recent.append((now,amps or [rssi]))
        while self.recent[0][0]<now-0.8: self.recent.popleft()
        # RMS temporal variation across subcarriers, or RSSI standard deviation.
        spread = math.sqrt(statistics.mean(statistics.pvariance(x)
                           for x in zip(*(v for _,v in self.recent))))
        score = round(spread*(100 if amps else 1),3)
        if self.limit is None and len(self.recent)>=4:
            self.cal.append((now,score))
            if now-self.cal[0][0]>=self.duration and len(self.cal)>=24:
                vals=[x for _,x in self.cal]
                med=statistics.median(vals)
                mad=statistics.median(abs(x-med) for x in vals)
                self.limit=round(med+max(5*mad,med*.35,1.5 if amps else .9),2)
        hit = score > self.limit if self.limit and len(self.recent) >= 4 else None
        if hit:
            self.hold = now + 1.2
        self.rows.append((now, rssi, score, amps, hit))

    def snapshot(self,now):
        rows=[r for r in self.rows if now-r[0]<30]
        live=bool(rows and now-rows[-1][0]<2 and self.status=='Live')
        return dict(now=now,rows=rows,mode=self.mode,
                    radio=[a for t,a in self.radio if now-t<30] if self.radio and now-self.radio[-1][0]<3 and self.status!='Waiting for USB' else [],channel=getattr(self,'channel',None),
                    rate=round(sum(r[0]>=now-3 for r in rows)/3,1),limit=self.limit,
                    progress=min(99,int(100*min((now-self.cal[0][0])/self.duration,len(self.cal)/24))) if self.cal else 0,
                    live=live,status=('No samples' if self.status=='Live' else self.status) if not live else
                    'Calibrating' if not self.limit else 'Collecting' if rows[-1][4] is None else 'Activity' if now<self.hold else 'Quiet')

monitor=Monitor()
def reader():
    while True:
        try:
            with serial.Serial(PORT or detect(),115200,timeout=1,exclusive=True) as usb:
                with lock:
                    monitor.__init__()
                    monitor.status='Connecting'
                while True:
                    line=usb.read_until(size=512).decode('ascii','ignore').strip()
                    try:
                        with lock: monitor.feed(line,clock())
                    except ValueError: pass
        except (serial.SerialException,OSError):
            with lock: monitor.status='Waiting for USB'
            time.sleep(2)

class Handler(BaseHTTPRequestHandler):
    def log_message(self,*args): pass
    def reply(self,body,mime='application/json'):
        self.send_response(200)
        self.send_header('Content-Type',mime)
        self.send_header('Cache-Control','no-store')
        self.send_header('Content-Length',str(len(body)))
        self.end_headers()
        self.wfile.write(body)
    def do_GET(self):
        if self.path=='/': return self.reply(page.read_bytes() if page.exists() else __loader__.get_data(str(page)),'text/html; charset=utf-8')
        if self.path=='/api':
            with lock: data=monitor.snapshot(clock())
            return self.reply(json.dumps(data,separators=(',',':')).encode())
        self.send_error(404)
    def do_POST(self):
        if self.path!='/calibrate' or self.headers.get('Origin') not in tuple(f'http://{h}:{self.server.server_port}' for h in ('localhost','127.0.0.1')):
            return self.send_error(403)
        with lock: monitor.calibrate(30)
        self.reply(b'{}')

if __name__=='__main__':
    httpd=ThreadingHTTPServer(('127.0.0.1',8001),Handler)
    if '--dual' in sys.argv:
        PORT=None
        second=ThreadingHTTPServer(('127.0.0.1',8002),Handler)
        threading.Thread(target=second.serve_forever,daemon=True).start()
    print('Ripple is running at http://localhost:8001',flush=True)
    threading.Thread(target=reader,daemon=True).start()
    httpd.serve_forever()
