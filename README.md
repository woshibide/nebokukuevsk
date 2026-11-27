# Nebokukuevsk

An openFrameworks piece for the Metamorphoses exhibition.
A heartbeat drives the deformation, brightness, camera distance, and Pure Data controls.

## Build and run on macOS

Install Xcode and unpack [openFrameworks 0.12.1 for macOS](https://openframeworks.cc/download/) beside this checkout as `../of_v0.12.1_osx_release`.
For the command-line build, you can also point `OF_ROOT` at the unpacked SDK.

```sh
./dev
```

This incrementally builds Debug and launches a 1024 × 768 window.
Use + and - to zoom while the heartbeat continues to move the camera.
Press O to hold the mesh at full opacity for inspection, then press O again to resume the heartbeat fade.
Press C to switch the fading caustics off or on.
Use `[` and `]` to lower or raise trace opacity independently of the mesh heartbeat.
The mesh starts with horizontal latitude lines visible.
Press L to cycle through both sets, longitude lines, and back to latitude.
After each keyboard adjustment, a two-second preview overlay shows line mode, pulse, traces, trace opacity and zoom.
Press S to queue a separate take with the current live settings.
The overlay confirms the filename when the save succeeds.
Press Escape to quit before the next run.
For the fullscreen piece, run `make Release && make RunRelease` or build and run the Release scheme in Xcode.
The Xcode project expects the sibling SDK layout.
Open `sound/main.pd` in plugdata, or in Pure Data with the ELSE objects available, for sound.
The app sends seven numeric fields to localhost UDP port 11999 every second frame.

## Record a movie

```sh
./record --list-queue            # show pending takes
./record --queue                 # export pending takes with sound, oldest first
./record                         # single movie from the latest look
./record 10                      # 10 seconds
./record --preset bin/data/presets/tuned.json -o ~/Movies/take.mp4
```

Run from a macOS desktop session with Python 3, FFmpeg on `PATH`, and plugdata installed in `/Applications`.
The tuned preset renders 30 seconds at 2880 × 2160 and 60 fps.
The default destination is a timestamped MP4 in `bin/recordings/`.
Rendering uses an offscreen framebuffer and can run slower than playback.
The script launches plugdata and replays the same heartbeat controls through `sound/voice.pd`, the synthesis patch shared with `sound/main.pd`.
Stereo goes straight from the patch into the movie, bypassing BlackHole and OBS.

## Save and recover presets

Each press of S adds a separate JSON file to `bin/data/presets/takes/`.
It captures the live wave and trace parameters, line family, heartbeat opacity toggle, keyboard zoom, performance seed and movie settings.
Run `./record --queue` to render one stereo MP4 per take in save order, including takes added while the queue is running.
Movies use the same basename as their JSON in `bin/recordings/`.
Completed takes keep their JSON and a `.done` marker, so rerunning the command resumes pending work after an interruption.
The first queue listing or export also preserves the old `saved.json` as a pending take if present.
The preview and single-movie recorder open the latest saved look by default, falling back to `bin/data/presets/tuned.json` before the first save.
Use an explicit preset to select another look.

```sh
./dev --preset looks/rings.json
./record --preset looks/rings.json
```

Edit `movie.seconds`, `width`, `height` and `fps` in the JSON to change the export format.
Use even pixel dimensions and a frame rate that divides the 120 Hz simulation rate, such as 24, 30 or 60.
An integer seed repeats the export's heartbeat sequence from the beginning.
A null seed chooses a fresh sequence.
Every MP4 embeds the resolved JSON, including the actual seed and any duration override, in its `nebokukuevsk_preset` tag.
Recover it directly into a reusable preset with FFprobe.

```sh
ffprobe -v error -show_entries format_tags=nebokukuevsk_preset -of default=nw=1:nk=1 ~/Movies/take.mp4 > recovered.json
./record --preset recovered.json
```

## Shape the waves

```sh
./dev --wrap 0
./dev --wrap 0.5
./dev --wrap 1 --noise midpoint
```

At zero wrap, the visible grid lines connect the noise-deformed points with straight segments.
At half wrap, roughly a hemisphere carries waves, with a feathered boundary.
At full wrap, every connection is eligible.
Each sine tapers to zero at both moving endpoints.

The default `displacement` driver bends an edge according to how differently its endpoints move.
The `midpoint` driver samples the magnitude of the noise field at the resting edge midpoint.
Edit the JSON `waves` section to tune bend, speed, segments, latitude, longitude and wrap.
Latitude and longitude use degrees on the undeformed form, with (0, 0) facing the initial camera.
The per-edge taper follows [Marek Bereza's windowed sine](https://www.mazbox.com/posts/poor-mans-caustics/).
The caustics keep half a second of visible line positions in model space, so orbit and zoom apply to the trails too.
Each trace expands slightly around the model origin and fades with age.
At a heartbeat reset the live mesh cuts to dark, leaving traces capped at `traces.opacity` (155 out of 255 in the tuned preset), even where many lines overlap.
Tune `traces.strength` for the contribution of each sample and `traces.halfLife` for its decay in seconds.
