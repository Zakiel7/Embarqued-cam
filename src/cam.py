import sys, time, os
from datetime import datetime
import serial
import cv2
import numpy as np

PORT = sys.argv[1]                      # ex : COM5
os.makedirs("camera", exist_ok=True)

ser = serial.Serial(PORT, 115200, timeout=1)
time.sleep(2)
ser.reset_input_buffer()

def read_frame():
    while True:                         # cherche l'en-tête AA 55
        b = ser.read(1)
        if not b:
            return None
        if b == b'\xAA' and ser.read(1) == b'\x55':
            break
    hdr = ser.read(4)
    if len(hdr) < 4:
        return None
    n = int.from_bytes(hdr, 'little')
    if n == 0 or n > 600000:
        return None
    data = ser.read(n)
    return data if len(data) == n else None

ser.write(b'S')
print("q = quitter | p = photo | r = début/fin d'enregistrement vidéo")

writer = None
stats = []                              # (heure, taille en octets)
last_frame = None
last_print = time.time()

while True:
    data = read_frame()
    if data is None:
        continue

    t0 = time.time()
    img = cv2.imdecode(np.frombuffer(data, np.uint8), cv2.IMREAD_COLOR)
    decode_ms = (time.time() - t0) * 1000
    if img is None:
        continue
    last_frame = img

    now = time.time()
    stats.append((now, len(data)))
    stats = [(t, s) for (t, s) in stats if now - t < 2]
    fps = len(stats) / 2.0
    kb_img = sum(s for _, s in stats) / len(stats) / 1024
    kb_s = fps * kb_img

    if writer:
        writer.write(img)

    view = img.copy()
    texte = f"{fps:.1f} fps | {kb_img:.0f} Ko/img | {kb_s:.0f} Ko/s | decode {decode_ms:.0f} ms"
    cv2.putText(view, texte + ("  REC" if writer else ""),
                (10, 25), cv2.FONT_HERSHEY_SIMPLEX, 0.5,
                (0, 0, 255) if writer else (0, 255, 0), 1)
    cv2.imshow("XIAO camera", view)

    if now - last_print > 1:            # affiche aussi dans le terminal
        print(texte)
        last_print = now

    k = cv2.waitKey(1) & 0xFF
    if k == ord('q'):
        break
    elif k == ord('p'):
        name = datetime.now().strftime("camera/photo_%Y%m%d_%H%M%S.jpg")
        cv2.imwrite(name, last_frame)
        print("Photo :", name)
    elif k == ord('r'):
        if writer:
            writer.release()
            writer = None
            print("Vidéo terminée")
        else:
            h, w = img.shape[:2]
            name = datetime.now().strftime("camera/video_%Y%m%d_%H%M%S.avi")
            writer = cv2.VideoWriter(name, cv2.VideoWriter_fourcc(*'MJPG'),
                                     max(fps, 5), (w, h))
            print("Enregistrement :", name)

ser.write(b'E')
if writer:
    writer.release()
cv2.destroyAllWindows()