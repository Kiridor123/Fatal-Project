// Game-specific hooks for Fatal Project (Xbox PAL/EU, TitleID 0x4D530059, XDK 4928)
#include "xdk/hle.h"

// IDirectSoundBuffer_SetRolloffFactor (0x105A79): XDK 4928 buffer 3D rolloff setter.
// The host software mixer uses the default rolloff factor of 1.0 (matching CDirectSoundStream_SetRolloffFactor),
// so stubbing this avoids dereferencing uninitialized CMcpxBuffer fields on HLE buffer handles.
X86_FUNC(sub_00105A79) {
    kernel::Return(ctx, 0, 3);  // S_OK, stdcall(this, flRolloffFactor, dwApply)
}

// IDirectSound_AddRef (0x104293): called by WMV movie player init (0x09C897) on Game Start.
// Our HLE IDirectSound object has no guest COM vtable, so stub AddRef directly.
X86_FUNC(sub_00104293) {
    kernel::Return(ctx, 2, 1);  // refcount, stdcall(this)
}
