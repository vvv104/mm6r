# Audio decoder fixtures

`silence.ogg` is one second of generated stereo silence at 44100 Hz, encoded
as Ogg Vorbis. It contains no game audio or music. Regenerate with:

```sh
ffmpeg -f lavfi -i anullsrc=r=44100:cl=stereo -t 1 -c:a libvorbis -q:a 1 -map_metadata -1 silence.ogg
```

The fixture exercises decoding, seeking, looping and end-of-stream behavior.
