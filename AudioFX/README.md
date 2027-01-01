# Stereo track inserts by Octobird

For Juno Chorus, Cassette and Euclidean Gate, use **Mix** to blend the effect with the dry signal. Start at a low setting and raise it while listening to the track in context.

## Juno Chorus

Try mode **I** on a sustained chord for slow movement. **II** increases modulation and **I+II** produces a faster pulse. **Manual** starts from mode I. Set **Rate** (0.1–8 Hz) for speed, **Depth** (0–5 ms) for delay variation and **Phase** (0–180°) for the offset between channels. Check the result in mono when using a wide phase offset.

## Cassette

Raise **Wow** for slow pitch drift and **Flutter** for faster fluctuations. **Speed** scales both rates from 0.25× to 4×. **Sat** adds saturation. **Age** rolls off bass and treble, adding uneven levels and asymmetric distortion at higher values. For subtle wear, start at 1× speed with low Wow and increase Age gradually.

## Euclidean Gate

Start playback with a sustained sound. Set **Division** to 1/16, **Steps** to 8 and **Beats** to 3 to hear three evenly distributed openings across eight sixteenth notes. Choose divisions from 1/4 to 1/32. Steps and Beats range from 1 to 32, with at most one hit per step. **Attack** controls the fade-in, **Hold** keeps the gate open and **Decay** controls the fade-out. The pattern follows song position. Stopping playback returns the signal to dry.

## Monomaker

Choose **Stereo** to route each input independently with **Left Pan** and **Right Pan**. The defaults (−100 and +100) preserve the stereo image. At 0, each output receives half of that input.

All other modes ignore pan and send the same signal to both outputs. **Left** and **Right** isolate one input. **Mid** averages the channels, **Side** takes half their difference and **Stereo Sum** adds them. Choose Mid for matching channels. Stereo Sum can raise the level by 6 dB. Reduce **Output** before summing hot signals or panning both inputs to one side. There is no limiter. Output ranges from −90 to +12 dB and defaults to 0 dB.

## DeClick

Use **Auto** for continuous detection, including slice changes without MIDI notes. **Notes** limits detection to the first 2 ms after each note-on or note-off. Both modes delay the stereo signal by one sample and leave your edit points intact.

Start with **Thresh** at −32 dB and lower it toward −60 dB for quieter clicks. **Time** sets how long the correction fades out (0.2–5 ms, default 1.5 ms). Reduce **Amount** from 100% if sharp attacks lose definition. Square waves can trigger false positives, and isolated impulses may pass through.
