import sys, time, wave, threading, array
from datetime import datetime
import serial

PORT = sys.argv[1]      # ex : COM5 sous Windows, /dev/ttyACM0 sous Linux
GAIN = 4                # le micro PDM est discret, ajuste si ça sature
RATE = 16000

ser = serial.Serial(PORT, 115200, timeout=0.1)
time.sleep(2)           # laisse la carte démarrer à l'ouverture du port
ser.reset_input_buffer()

stop = threading.Event()
threading.Thread(target=lambda: (input(), stop.set()), daemon=True).start()

ser.write(b'S')
print("Enregistrement... appuie sur Entrée pour arrêter")
data = bytearray()
while not stop.is_set():
    data += ser.read(4096)

ser.write(b'E')
time.sleep(0.3)
while True:             # vide ce qui reste dans le tampon
    chunk = ser.read(4096)
    if not chunk:
        break
    data += chunk

data = data[: len(data) // 2 * 2]
samples = array.array('h')
samples.frombytes(bytes(data))
for i, s in enumerate(samples):
    samples[i] = max(-32768, min(32767, s * GAIN))

name = datetime.now().strftime("rec_%Y%m%d_%H%M%S.wav")
with wave.open(name, "wb") as w:
    w.setnchannels(1)
    w.setsampwidth(2)
    w.setframerate(RATE)
    w.writeframes(samples.tobytes())
print(f"Sauvegardé : {name} ({len(samples)/RATE:.1f} s)")