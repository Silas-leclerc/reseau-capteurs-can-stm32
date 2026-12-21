"""Test Qt du retour carte, sans materiel ni commande moteur."""
import sys,struct,time
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock,patch
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'ihm'))
from PySide6.QtWidgets import QApplication
from app import Window
from protocol import vl_command
app=QApplication([])
window=Window(SimpleNamespace(demo=False,interface='pcan',channel='PCAN_USBBUS1'))
window.timer.stop()
bus=Mock();bus.recv_frame.return_value=None
with patch('app.open_bus',return_value=bus):window.toggle_connection()
assert not window.alternate.isChecked()
def feedback(mode):
    # Capteurs invalides: le mode reste une information valide.
    frame=(3,struct.pack('<BHhHB',255,65535,-32768,65535,mode|6))
    bus.recv_frame.side_effect=[frame,None]
    window.tick();bus.recv_frame.side_effect=None
feedback(1)
assert window.vl.currentIndex()==1
assert 'Distance' in window.vl_status.text()
bus.send_frame.assert_not_called() # pas d'echo CAN
feedback(0)
assert window.vl.currentIndex()==0
bus.send_frame.assert_not_called()
window.vl.setCurrentIndex(1)
bus.send_frame.assert_called_once_with(*vl_command(1))
feedback(1)
assert 'Distance' in window.vl_status.text()
bus.send_frame.reset_mock()
window.last_command=0;window.tick()
bus.send_frame.assert_not_called() # le renouvellement ne force pas le VL
window.disconnect();window.tick()
assert 'indisponible' in window.vl_status.text()
window.close()
print('Qt: switch physique -> IHM, IHM -> carte, aucun echo ni renouvellement VL OK')
