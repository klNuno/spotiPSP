# Changes to cspot

A modified copy of [cspot](https://github.com/michal4132/cspot) at `fedf7fcefafde024642f9dbdd9591828ac391b32`, Copyright (C) 2020 feelfreelinux & alufers, GPL-3.0-or-later.

Modified by meetsu for Spotivita and spotiPSP, from September to December 2026: time limits of the network, thread stacks, PCM buffering, transfers by Connect, audio quality, songs read ahead. Each change and its date: `git log -- vendor/cspot`.

`support/` stands for the library bell, which this version of cspot needs and which has no licence. Nothing of bell is left here:

- `JSONObject` and `WrappedMutex.h` come from cspot itself, at [`fe14a05`](https://github.com/feelfreelinux/cspot/tree/fe14a05), the last version that held them, unchanged. `WrappedSemaphore` and `AudioSink.h` come from there too: the first gained a wait with a time limit, the second plain buffers and the loudness of a song. GPL-3.0-or-later.
- `Crypto`, `Log`, `NanoPBHelper.h`, `Queue.h`, `Task.h` and `Floats.h` were written for spotiPSP in December 2026.
