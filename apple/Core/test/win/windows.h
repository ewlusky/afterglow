/* GlowCore's tests – as much of Windows as rolitap (tools/rolitap.c) calls, for tapsim.c to answer.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 * Not Windows' header: its names, with the shapes and the widths the tool leans on (a LONG and a DWORD are 32 bits
 * there, whatever a long is here). tapsim.c has the functions. */
#ifndef TAP_WINDOWS_H
#define TAP_WINDOWS_H
#include <stddef.h>
#include <stdint.h>
typedef int32_t LONG;
typedef uint32_t DWORD, UINT, MMRESULT;
typedef uintptr_t DWORD_PTR;
typedef char *LPSTR;
typedef int HMIDIIN, HMIDIOUT;
#define CALLBACK
#define MIM_DATA 0x3C3
#define MIM_LONGDATA 0x3C4
#define MIM_LONGERROR 0x3C6
#define MHDR_DONE 1u
#define MHDR_PREPARED 2u
#define MMSYSERR_ALLOCATED 4u
#define CALLBACK_NULL 0u
#define CALLBACK_FUNCTION 0x30000u
typedef struct { LPSTR lpData; DWORD dwBufferLength, dwBytesRecorded, dwFlags; } MIDIHDR;
typedef struct { char szPname[32]; } MIDIINCAPSA, MIDIOUTCAPSA;

/* (one thread here: the pretend instruments answer inside Sleep) */
static inline LONG InterlockedIncrement(volatile LONG *p) { return ++*p; }
static inline LONG InterlockedOr(volatile LONG *p, LONG v) { const LONG was = *p; *p |= v; return was; }
static inline LONG InterlockedExchange(volatile LONG *p, LONG v) { const LONG was = *p; *p = v; return was; }

DWORD timeGetTime(void);
DWORD GetTickCount(void);
MMRESULT timeBeginPeriod(UINT ms);
MMRESULT timeEndPeriod(UINT ms);
void Sleep(DWORD ms);
UINT midiInGetNumDevs(void);
UINT midiOutGetNumDevs(void);
MMRESULT midiInGetDevCapsA(UINT port, MIDIINCAPSA *caps, UINT size);
MMRESULT midiOutGetDevCapsA(UINT port, MIDIOUTCAPSA *caps, UINT size);
MMRESULT midiInOpen(HMIDIIN *h, UINT port, DWORD_PTR callback, DWORD_PTR user, DWORD how);
MMRESULT midiOutOpen(HMIDIOUT *h, UINT port, DWORD_PTR callback, DWORD_PTR user, DWORD how);
MMRESULT midiInPrepareHeader(HMIDIIN h, MIDIHDR *b, UINT size);
MMRESULT midiInUnprepareHeader(HMIDIIN h, MIDIHDR *b, UINT size);
MMRESULT midiInAddBuffer(HMIDIIN h, MIDIHDR *b, UINT size);
MMRESULT midiInStart(HMIDIIN h);
MMRESULT midiInStop(HMIDIIN h);
MMRESULT midiInReset(HMIDIIN h);
MMRESULT midiInClose(HMIDIIN h);
MMRESULT midiOutPrepareHeader(HMIDIOUT h, MIDIHDR *b, UINT size);
MMRESULT midiOutUnprepareHeader(HMIDIOUT h, MIDIHDR *b, UINT size);
MMRESULT midiOutLongMsg(HMIDIOUT h, MIDIHDR *b, UINT size);
MMRESULT midiOutClose(HMIDIOUT h);
#endif
