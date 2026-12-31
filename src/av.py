import sys, time, os, wave, shutil, subprocess
from datetime import datetime
import serial
import cv2
import numpy as np

PORT = sys.argv[1]
GAIN = 4                 # gain du micro
RATE = 16000
OUT_FPS = 20             # cadence fixe de la vidéo finale
AUDIO_SHIFT_MS = 0       # ajuste si le son est en avance (+) ou en retard (-)
os.makedirs("av", exist_ok=True)

ser = serial.Serial(PORT, 115200, timeout=1)
try:
    ser.set_buffer_size(rx_size=1 << 20)   # gros tampon, Windows
except Exception:
    pass
time.sleep(2)
ser.reset_input_buffer()

def read_packet():
    while True:
        b = ser.read(1)
        if not b:
            return None
        if b == b'\xAA' and ser.read(1) == b'\x55':
            break
    h = ser.read(9)
    if len(h) < 9:
        return None
    typ = chr(h[0])
    n = int.from_bytes(h[1:5], 'little')
    ts = int.from_bytes(h[5:9], 'little')
    if n == 0 or n > 600000 or typ not in 'AV':
        return None
    data = ser.read(n)
    return (typ, ts, data) if len(data) == n else None

def decode(jpg):
    return cv2.imdecode(np.frombuffer(jpg, np.uint8), cv2.IMREAD_COLOR)

def save_recording(frames, audio_chunks, rec_start):
    if len(frames) < 2:
        print("Enregistrement trop court")
        return
    base = datetime.now().strftime("av/rec_%Y%m%d_%H%M%S")

    # Vidéo à cadence fixe, en répétant ou sautant des images selon leur horodatage
    first = decode(frames[0][1])
    h, w = first.shape[:2]
    vw = cv2.VideoWriter(base + "_video.avi", cv2.VideoWriter_fourcc(*'MJPG'),
                         OUT_FPS, (w, h))
    n_out = max(1, int(frames[-1][0] / 1000 * OUT_FPS))
    idx, cur, cur_idx = 0, first, 0
    for k in range(n_out):
        t = k * 1000.0 / OUT_FPS
        while idx + 1 < len(frames) and frames[idx + 1][0] <= t:
            idx += 1
        if idx != cur_idx:
            cur, cur_idx = decode(frames[idx][1]), idx
        vw.write(cur)
    vw.release()

    # Audio : silence au début si le premier paquet arrive un peu après le début de la vidéo
    pcm = bytearray()
    if audio_chunks:
        offset_ms = audio_chunks[0][0] - rec_start + AUDIO_SHIFT_MS
        if offset_ms > 0:
            pcm += bytes(int(offset_ms / 1000 * RATE) * 2)
        for _, d in audio_chunks:
            pcm += d
    pcm = pcm[: len(pcm) // 2 * 2]
    samples = np.frombuffer(bytes(pcm), dtype=np.int16).astype(np.int32) * GAIN
    samples = np.clip(samples, -32768, 32767).astype(np.int16)
    with wave.open(base + "_audio.wav", "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(RATE)
        wf.writeframes(samples.tobytes())

    # Assemblage
    if shutil.which("ffmpeg"):
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error",
                        "-i", base + "_video.avi", "-i", base + "_audio.wav",
                        "-c:v", "libx264", "-preset", "veryfast", "-crf", "23",
                        "-pix_fmt", "yuv420p", "-c:a", "aac", base + ".mp4"])
        print("Vidéo avec son :", base + ".mp4")
    else:
        print("ffmpeg introuvable, fichiers séparés :", base + "_video.avi et _audio.wav")

ser.write(b'S')
import threading, queue

q = queue.Queue()
running = True

def reader():
    while running:
        pkt = read_packet()
        if pkt:
            q.put(pkt)

ser.write(b'S')
threading.Thread(target=reader, daemon=True).start()
print("q = quitter | p = photo | r = début/fin d'enregistrement")

recording = False
rec_start = 0
frames, audio_chunks = [], []
stats = []
last_img = None
last_print = time.time()

while True:
    try:
        typ, ts, data = q.get(timeout=0.5)
    except queue.Empty:
        continue

    if typ == 'A':
        if recording and ts >= rec_start:
            audio_chunks.append((ts, data))
        continue

    if recording:
        frames.append((ts - rec_start, data))

    now = time.time()
    stats.append((now, len(data)))
    stats = [(t, s) for (t, s) in stats if now - t < 2]
    fps = len(stats) / 2.0
    kb_img = sum(s for _, s in stats) / len(stats) / 1024

    if q.qsize() > 3:            # PC en retard : on n'affiche pas cette image
        continue

    img = decode(data)
    if img is None:
        continue
    last_img = img

    view = img.copy()
    texte = f"{fps:.1f} fps | {kb_img:.0f} Ko/img | {fps*kb_img:.0f} Ko/s"
    cv2.putText(view, texte + ("  REC" if recording else ""), (10, 25),
                cv2.FONT_HERSHEY_SIMPLEX, 0.6,
                (0, 0, 255) if recording else (0, 255, 0), 2)
    cv2.imshow("XIAO camera", view)
    if now - last_print > 1:
        print(texte)
        last_print = now

    k = cv2.waitKey(1) & 0xFF
    if k == ord('q'):
        break
    elif k == ord('p'):
        name = datetime.now().strftime("av/photo_%Y%m%d_%H%M%S.jpg")
        cv2.imwrite(name, last_img)
        print("Photo :", name)
    elif k == ord('r'):
        if not recording:
            recording = True
            rec_start = ts
            frames, audio_chunks = [], []
            print("Enregistrement...")
        else:
            recording = False
            ser.write(b'E')
            time.sleep(0.3)
            while not q.empty():
                q.get_nowait()
            ser.reset_input_buffer()
            save_recording(frames, audio_chunks, rec_start)
            frames, audio_chunks = [], []
            ser.write(b'S')
            print("Aperçu relancé")

running = False
ser.write(b'E')
cv2.destroyAllWindows()