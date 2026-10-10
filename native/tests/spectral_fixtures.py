"""Synthetic provenance fixtures. Requires numpy, flac, lame and lame decoding.
Usage: python spectral_fixtures.py OUTPUT_DIR
Then run spectral_test FILE expected (cut/broad/uncertain/lossy).
No copyrighted audio or user library files are used.
"""
from pathlib import Path
import sys, subprocess, wave
import numpy as np
root = Path(sys.argv[1]); root.mkdir(parents=True, exist_ok=True)
rate = 44100
rng = np.random.default_rng(1300)
noise = rng.normal(0, 0.08, rate * 10)
spectrum = np.fft.rfft(noise)
spectrum[np.fft.rfftfreq(len(noise), 1/rate) > 16000] = 0
limited = np.fft.irfft(spectrum, n=len(noise))
fixtures = {'broad': noise, 'cut': limited, 'silence': np.zeros_like(noise),
            'tone': 0.2*np.sin(2*np.pi*440*np.arange(len(noise))/rate),
            'quiet': noise*0.00001, 'short': noise[:rate//2]}
for name, samples in fixtures.items():
    # Opposite-phase stereo also checks that channel mixing does not hide content.
    pcm = np.clip(np.column_stack((samples, -samples))*32767, -32768, 32767).astype('<i2')
    wav = root / (name+'.wav')
    with wave.open(str(wav), 'wb') as f:
        f.setnchannels(2); f.setsampwidth(2); f.setframerate(rate); f.writeframes(pcm.tobytes())
    subprocess.run(['flac', '-f', '-s', str(wav), '-o', str(root/(name+'.flac'))], check=True)
subprocess.run(['lame', '--silent', '-b', '128', str(root/'broad.wav'), str(root/'lossy.mp3')], check=True)
subprocess.run(['lame', '--silent', '--decode', str(root/'lossy.mp3'), str(root/'transcoded.wav')], check=True)
subprocess.run(['flac', '-f', '-s', str(root/'transcoded.wav'), '-o', str(root/'transcoded.flac')], check=True)
(root/'mp3-renamed.flac').write_bytes((root/'lossy.mp3').read_bytes())
