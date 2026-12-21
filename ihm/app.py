"""IHM Qt des trois cartes. python app.py --demo pour une demonstration sans materiel."""
import argparse
import json
import math
from pathlib import Path
import sys
import time
from PySide6.QtCore import Qt,QTimer
from PySide6.QtGui import QFont,QSurfaceFormat,QPainter,QColor
from PySide6.QtWidgets import (QApplication,QMainWindow,QWidget,QVBoxLayout,QHBoxLayout,
    QGridLayout,QLabel,QGroupBox,QPushButton,QComboBox,QLineEdit,QDoubleSpinBox,QSpinBox,
    QProgressBar,QCheckBox,QFileDialog)
from PySide6.QtOpenGLWidgets import QOpenGLWidget
from OpenGL import GL
from protocol import State,motor_command,vl_command
from transport import open_bus

class OrientationView(QOpenGLWidget):
    def __init__(self):
        super().__init__();self.angles=(0,0,0);self.valid=False;self.error=''
        self.setMinimumSize(340,280)
    def initializeGL(self):
        GL.glClearColor(.035,.055,.09,1);GL.glEnable(GL.GL_DEPTH_TEST)
    def resizeGL(self,w,h):
        GL.glViewport(0,0,w,h)
    def paintGL(self):
        try:
            GL.glClear(GL.GL_COLOR_BUFFER_BIT|GL.GL_DEPTH_BUFFER_BIT)
            GL.glMatrixMode(GL.GL_PROJECTION);GL.glLoadIdentity()
            ratio=self.width()/max(1,self.height());GL.glOrtho(-2.5*ratio,2.5*ratio,-2.5,2.5,-10,10)
            GL.glMatrixMode(GL.GL_MODELVIEW);GL.glLoadIdentity()
            GL.glRotatef(-55,1,0,0);GL.glRotatef(-25,0,0,1)
            GL.glLineWidth(2);GL.glBegin(GL.GL_LINES)
            for axis,color in [((2,0,0),(1,.35,.35)),((0,2,0),(.3,1,.6)),((0,0,2),(.4,.6,1))]:
                GL.glColor3f(*color);GL.glVertex3f(0,0,0);GL.glVertex3f(*axis)
            GL.glEnd()
            roll,pitch,yaw=self.angles
            GL.glRotatef(yaw,0,0,1);GL.glRotatef(pitch,0,1,0);GL.glRotatef(roll,1,0,0)
            faces=[((0,.7,.5),[(-1,-.6,.1),(1,-.6,.1),(1,.6,.1),(-1,.6,.1)]),
                   ((.05,.25,.2),[(-1,-.6,-.1),(-1,.6,-.1),(1,.6,-.1),(1,-.6,-.1)]),
                   ((.08,.4,.3),[(-1,-.6,-.1),(1,-.6,-.1),(1,-.6,.1),(-1,-.6,.1)]),
                   ((.08,.4,.3),[(-1,.6,-.1),(-1,.6,.1),(1,.6,.1),(1,.6,-.1)]),
                   ((.1,.5,.35),[(1,-.6,-.1),(1,.6,-.1),(1,.6,.1),(1,-.6,.1)]),
                   ((.1,.5,.35),[(-1,-.6,-.1),(-1,-.6,.1),(-1,.6,.1),(-1,.6,-.1)])]
            GL.glBegin(GL.GL_QUADS)
            for color,vertices in faces:
                GL.glColor3f(*(color if self.valid else (.25,.28,.32)))
                for v in vertices:GL.glVertex3f(*v)
            GL.glColor3f(.9,.75,.3)
            for v in [(0,-.15,.11),(.8,-.15,.11),(.8,.15,.11),(0,.15,.11)]:GL.glVertex3f(*v)
            GL.glEnd();self.error=''
        except Exception as exc:self.error=str(exc)
        painter=QPainter(self);painter.setPen(QColor('#c7d5e8'))
        painter.drawText(14,24,'X rouge · Y vert · Z bleu')
        painter.drawText(14,self.height()-14,self.error or ('Orientation reçue' if self.valid else 'Orientation indisponible'))
        painter.end()

class Metric(QGroupBox):
    def __init__(self,title,unit,limit):
        super().__init__(title);self.unit=unit;layout=QVBoxLayout(self)
        self.number=QLabel('—');self.number.setFont(QFont('Segoe UI',22,QFont.Weight.Bold))
        self.bar=QProgressBar();self.bar.setRange(0,limit);self.bar.setTextVisible(False)
        self.age=QLabel('En attente');layout.addWidget(self.number);layout.addWidget(self.bar);layout.addWidget(self.age)
    def display(self,sample,fresh):
        if sample and sample.valid:
            self.number.setText(f'{sample.value:.1f} {self.unit}');self.bar.setValue(round(sample.value))
            age=time.monotonic()-sample.timestamp
            self.age.setText(('Dernière mesure · ' if fresh else 'Ancienne mesure · ')+f'{age:.1f} s')
        else:self.number.setText('—');self.bar.setValue(0);self.age.setText('Mesure invalide' if sample else 'En attente')
        self.number.setStyleSheet('color: #5ce1ba' if fresh else 'color: #8797ac')

class Window(QMainWindow):
    def __init__(self,args):
        super().__init__();self.args=args;self.bus=None;self.state=State();self.capture=None
        self.last_command=0;self.last_switch=0;self.desired=0;self.errors=0
        self.setWindowTitle('Réseau de capteurs · Supervision CAN');self.resize(1180,830)
        root=QWidget();self.setCentralWidget(root);layout=QVBoxLayout(root)
        title=QLabel('RÉSEAU DE CAPTEURS');title.setFont(QFont('Segoe UI',20,QFont.Weight.Bold));layout.addWidget(title)
        self.banner=QLabel('Déconnecté · aucune commande envoyée');layout.addWidget(self.banner)
        row=QHBoxLayout();self.transport=QComboBox();self.transport.addItems(['demo','pcan','socketcan','maccan'])
        self.transport.setCurrentText('demo' if args.demo else args.interface)
        self.channel=QLineEdit(args.channel);self.connect_button=QPushButton('Connecter')
        self.transport.currentTextChanged.connect(lambda name:self.channel.setText(
            {'pcan':'PCAN_USBBUS1','socketcan':'can0','maccan':'0x51','demo':'sans matériel'}[name]))
        self.connect_button.clicked.connect(self.toggle_connection)
        row.addWidget(QLabel('Connexion'));row.addWidget(self.transport);row.addWidget(self.channel)
        row.addWidget(self.connect_button);self.record=QPushButton('Enregistrer les trames');self.record.clicked.connect(self.toggle_capture);row.addWidget(self.record)
        layout.addLayout(row)
        content=QHBoxLayout();left=QVBoxLayout();grid=QGridLayout();self.metrics={}
        for i,(key,title,unit,maximum) in enumerate([
            ('pressure','Pression','hPa',1200),('temperature','Température','°C',60),
            ('humidity','Humidité','%',100),('wind','Vitesse du vent','km/h',100),
            ('light','Luminosité','lux',2000),('distance','Distance','mm',600)]):
            metric=Metric(title,unit,maximum);self.metrics[key]=metric;grid.addWidget(metric,i//2,i%2)
        left.addLayout(grid)
        self.board_status=QLabel('Carte1 : attente  ·  Carte2 : attente  ·  Carte3 : attente');left.addWidget(self.board_status)
        content.addLayout(left,3);right=QVBoxLayout()
        imu=QGroupBox('Centrale inertielle · Madgwick');imlayout=QVBoxLayout(imu)
        self.view=OrientationView();imlayout.addWidget(self.view)
        self.angles=QLabel('Roulis —  ·  Tangage —  ·  Lacet —');imlayout.addWidget(self.angles)
        self.raw=QLabel('Accélération —\nGyroscope —');imlayout.addWidget(self.raw)
        note=QLabel('Le lacet est relatif : sans magnétomètre, il peut dériver.');note.setWordWrap(True);imlayout.addWidget(note)
        right.addWidget(imu)
        motor=QGroupBox('Moteur Dynamixel');ml=QVBoxLayout(motor);buttons=QHBoxLayout()
        for label,mode in [('Arrêt',0),('Marche',1),('Automatique',2)]:
            b=QPushButton(label);b.clicked.connect(lambda checked=False,m=mode:self.set_motor(m));buttons.addWidget(b)
        ml.addLayout(buttons);settings=QHBoxLayout();self.threshold=QDoubleSpinBox();self.threshold.setRange(1,100);self.threshold.setValue(10);self.threshold.setSuffix(' km/h')
        self.velocity=QSpinBox();self.velocity.setRange(0,200);self.velocity.setValue(140)
        settings.addWidget(QLabel('Seuil vent'));settings.addWidget(self.threshold);settings.addWidget(QLabel('Consigne moteur'));settings.addWidget(self.velocity);ml.addLayout(settings)
        self.motor_status=QLabel('Mode demandé : arrêt · retour carte en attente');self.motor_status.setWordWrap(True);ml.addWidget(self.motor_status)
        right.addWidget(motor)
        vl=QGroupBox('Capteur luminosité / distance');vlrow=QHBoxLayout(vl)
        self.vl=QComboBox();self.vl.addItems(['Luminosité','Distance']);self.vl.currentIndexChanged.connect(self.send_vl)
        self.alternate=QCheckBox('Alterner toutes les 5 s');self.alternate.setChecked(False)
        self.vl_status=QLabel('Mode carte : en attente')
        vlrow.addWidget(self.vl);vlrow.addWidget(self.alternate);vlrow.addWidget(self.vl_status);right.addWidget(vl)
        content.addLayout(right,4);layout.addLayout(content)
        self.footer=QLabel('CAN 500 kbit/s · les valeurs simulées sont identifiées · commande moteur renouvelée chaque seconde');layout.addWidget(self.footer)
        self.timer=QTimer(self);self.timer.timeout.connect(self.tick);self.timer.start(50)
        if args.demo:QTimer.singleShot(0,self.toggle_connection)
    def send(self,frame):
        if self.bus:
            self.bus.send_frame(*frame)
            if self.capture:
                self.capture.write(json.dumps(dict(time=time.time(),direction='tx',id=frame[0],hex=bytes(frame[1]).hex(),demo=self.transport.currentText()=='demo'))+'\n');self.capture.flush()
    def board_present(self,board):
        received=self.state.boards.get(board)
        return self.bus is not None and received is not None and time.monotonic()-received<3
    def set_motor(self,mode):
        if not self.bus:
            self.banner.setText('Connecter le bus avant de commander le moteur');return
        if not self.board_present('motor'):
            self.banner.setText('Carte moteur absente : commande non envoyée');return
        try:
            self.send(motor_command(mode,self.threshold.value(),self.velocity.value()));self.desired=mode
            self.last_command=0
        except Exception as exc:self.disconnect();self.banner.setText(f'Échec commande moteur : {exc}')
    def send_vl(self):
        if self.board_present('env'):
            try:
                self.send(vl_command(self.vl.currentIndex()))
                self.vl_status.setText('Changement demandé · attente du retour carte')
                self.last_switch=time.monotonic()
            except Exception as exc:self.disconnect();self.banner.setText(f'Échec commande capteur : {exc}')
    def toggle_connection(self):
        if self.bus:self.disconnect();return
        try:
            self.bus=open_bus(self.transport.currentText(),self.channel.text());self.state=State();self.desired=0
            self.last_command=0;self.last_switch=time.monotonic();self.connect_button.setText('Déconnecter')
            self.connected_at=time.monotonic()
            self.transport.setEnabled(False);self.channel.setEnabled(False)
            self.banner.setText('DÉMONSTRATION · mesures simulées, aucun matériel utilisé' if self.transport.currentText()=='demo' else 'Bus CAN connecté · attente des cartes')
            # Attendre une mesure valide avant toute emission vers une carte.
        except Exception as exc:self.disconnect();self.banner.setText(f'Connexion impossible : {exc}')
    def disconnect(self):
        motor_present=self.board_present('motor')
        bus,self.bus=self.bus,None;self.desired=0
        if bus:
            try:
                if motor_present:bus.send_frame(*motor_command(0,self.threshold.value(),self.velocity.value()))
            except Exception:pass
            try:bus.shutdown()
            except Exception:pass
        self.connect_button.setText('Connecter');self.banner.setText('Déconnecté · arrêt demandé au moteur')
        self.transport.setEnabled(True);self.channel.setEnabled(True)
    def toggle_capture(self):
        if self.capture:self.capture.close();self.capture=None;self.record.setText('Enregistrer les trames');return
        name,_=QFileDialog.getSaveFileName(self,'Enregistrer une capture','capture_can.jsonl','JSONL (*.jsonl)')
        if name:
            try:self.capture=open(name,'x',encoding='utf-8');self.record.setText('Arrêter la capture')
            except OSError as exc:self.banner.setText(f'Capture impossible : {exc}')
    def tick(self):
        now=time.monotonic()
        if self.bus:
            try:
                for _ in range(200):
                    frame=self.bus.recv_frame()
                    if frame is None:break
                    identifier,data=frame
                    if self.capture:
                        self.capture.write(json.dumps(dict(time=time.time(),direction='rx',id=identifier,hex=bytes(data).hex(),demo=self.transport.currentText()=='demo'))+'\n');self.capture.flush()
                    try:
                        message=self.state.feed(identifier,data,now)
                        if message and message['board']=='env':
                            # Retour de la carte: aucune emission ni boucle d'echo.
                            blocked=self.vl.blockSignals(True)
                            self.vl.setCurrentIndex(message['mode'])
                            self.vl.blockSignals(blocked)
                            self.vl_status.setText('Mode carte : '+self.vl.currentText())
                    except ValueError:self.errors+=1
                if now-self.last_command>=1:
                    self.last_command=now
                    if self.board_present('motor'):
                        self.send(motor_command(self.desired,self.threshold.value(),self.velocity.value()))
                    else:self.desired=0
                if not self.state.boards and now-self.connected_at>=3:
                    self.banner.setText('Aucune mesure valide : vérifier les cartes, le bus CAN et les firmwares compatibles')
                if self.board_present('env') and self.alternate.isChecked() and now-self.last_switch>=5:
                    self.last_switch=now;self.vl.setCurrentIndex(1-self.vl.currentIndex())
            except Exception as exc:self.disconnect();self.banner.setText(f'Erreur CAN : {exc}')
        for key,metric in self.metrics.items():metric.display(self.state.samples.get(key),self.bus is not None and self.state.fresh(key,now))
        if not self.board_present('env'):self.vl_status.setText('Mode carte : indisponible')
        statuses=[]
        for board,label in [('motor','Carte1'),('env','Carte2'),('imu','Carte3')]:
            received=self.state.boards.get(board)
            statuses.append(label+(' : présente' if self.bus and received is not None and now-received<3 else ' : absente'))
        self.board_status.setText('  ·  '.join(statuses))
        attitude=self.state.samples.get('attitude');valid=self.bus is not None and self.state.fresh('attitude',now)
        self.view.valid=valid
        if valid:
            self.view.angles=attitude.value
            r,p,y=attitude.value;self.angles.setText(f'Roulis {r:.1f}° · Tangage {p:.1f}° · Lacet {y:.1f}°')
        else:self.angles.setText('Orientation indisponible ou ancienne')
        self.view.update()
        lines=[]
        for key,label,unit in [('accel','Accélération','g'),('gyro','Gyroscope','rad/s')]:
            s=self.state.samples.get(key)
            values='  /  '.join(f'{x:.3f}' for x in s.value) if self.bus and self.state.fresh(key,now) else '—'
            lines.append(f'{label} : {values} {unit}')
        self.raw.setText('\n'.join(lines))
        mode=self.state.samples.get('mode');running=self.state.samples.get('running');threshold=self.state.samples.get('threshold')
        observed=['arrêt','marche','automatique'][mode.value] if self.bus and self.state.fresh('mode',now) else 'en attente'
        state=('rotation demandée' if running.value else 'arrêt demandé') if self.bus and self.state.fresh('running',now) else 'sans retour récent'
        desired=['arrêt','marche','automatique'][self.desired]
        self.motor_status.setText(f'Mode demandé : {desired} · carte : {observed}\n{state} (consigne, sans mesure mécanique)')
        self.footer.setText(f'CAN 500 kbit/s · {self.state.frames} trames décodées · {self.errors} trames rejetées · renouvellement 1 s')
    def closeEvent(self,event):
        self.timer.stop();self.disconnect()
        if self.capture:self.capture.close()
        event.accept()

def main():
    parser=argparse.ArgumentParser();parser.add_argument('--demo',action='store_true')
    parser.add_argument('--interface',default='pcan' if sys.platform=='win32' else ('maccan' if sys.platform=='darwin' else 'socketcan'))
    parser.add_argument('--channel',default='PCAN_USBBUS1' if sys.platform=='win32' else ('0x51' if sys.platform=='darwin' else 'can0'))
    parser.add_argument('--screenshot',type=Path);args=parser.parse_args()
    fmt=QSurfaceFormat();fmt.setVersion(2,1);fmt.setProfile(QSurfaceFormat.OpenGLContextProfile.CompatibilityProfile);fmt.setDepthBufferSize(24);QSurfaceFormat.setDefaultFormat(fmt)
    app=QApplication(sys.argv);app.setStyle('Fusion')
    app.setStyleSheet('QWidget {background:#101b2c;color:#deebfb;font-size:13px;} QGroupBox {border:1px solid #30435d;border-radius:8px;margin-top:14px;padding-top:12px;} QGroupBox::title {subcontrol-origin:margin;left:12px;padding:0 5px;} QPushButton {background:#24465f;border:1px solid #41647c;border-radius:5px;padding:8px;} QPushButton:hover {background:#326380;} QLineEdit,QComboBox,QSpinBox,QDoubleSpinBox {background:#1c2c40;padding:5px;border:1px solid #3b4d66;} QProgressBar {background:#1c2c40;border:none;max-height:7px;} QProgressBar::chunk {background:#46c9a3;}')
    window=Window(args);window.show()
    if args.screenshot:
        def screenshot():
            args.screenshot.parent.mkdir(parents=True,exist_ok=True)
            window.grab().save(str(args.screenshot));print('OpenGL valid:',window.view.isValid(),flush=True);window.close();app.quit()
        QTimer.singleShot(6500,screenshot)
    return app.exec()
if __name__=='__main__':raise SystemExit(main())
