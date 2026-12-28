import wave
with wave.open('build/silent.wav','wb') as w:
    w.setparams((1,2,32000,0,'NONE','NONE'))
    w.writeframes(bytes(16000))
