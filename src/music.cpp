// Plays one music file (MP3, WAV, M4A...) in a loop: decoded with Media Foundation, played with waveOut.
#include "render.h"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mmsystem.h>
#pragma comment(lib, "mfplat")
#pragma comment(lib, "mfreadwrite")
#pragma comment(lib, "mfuuid")
#pragma comment(lib, "winmm")
static HWAVEOUT out; static WAVEHDR hdr; static std::vector<BYTE> pcm; static std::wstring loaded; static WAVEFORMATEX wf;
template <class T> static void drop(T*& p) { if (p) p->Release(); p = 0; }

static bool decode(const std::wstring& f, int start) {
  static int from = 0; if (loaded == f && from == start && pcm.size()) return true;
  static HMODULE mf = LoadLibraryW(L"mfplat.dll"), mr = LoadLibraryW(L"mfreadwrite.dll"); if (!mf || !mr) { logf("music: this Windows has no media features"); return false; }
  pcm.clear(); loaded = f; from = start; HRESULT co = CoInitializeEx(0, COINIT_MULTITHREADED); HRESULT h = MFStartup(MF_VERSION, MFSTARTUP_LITE);
  if (FAILED(h)) { logf("music: Media Foundation %08x", (unsigned)h); if (SUCCEEDED(co)) CoUninitialize(); return false; }
  IMFSourceReader* r = 0; IMFMediaType *t = 0, *c = 0; WAVEFORMATEX* w = 0; UINT32 n = 0; const DWORD A = (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM;
  h = MFCreateSourceReaderFromURL(f.c_str(), 0, &r);
  if (SUCCEEDED(h)) { MFCreateMediaType(&t); t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio); t->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM); t->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16); r->SetStreamSelection((DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE); r->SetStreamSelection(A, TRUE); h = r->SetCurrentMediaType(A, 0, t); }
  if (SUCCEEDED(h)) h = r->GetCurrentMediaType(A, &c);
  if (SUCCEEDED(h)) h = MFCreateWaveFormatExFromMFMediaType(c, &w, &n);
  if (SUCCEEDED(h)) {
    wf = *w; wf.cbSize = 0; wf.wFormatTag = WAVE_FORMAT_PCM; const size_t limit = (size_t)wf.nAvgBytesPerSec*30;      // a party lasts 17 seconds
    if (start > 0) { PROPVARIANT v; PropVariantInit(&v); v.vt = VT_I8; v.hVal.QuadPart = start*10000000LL; r->SetCurrentPosition(GUID_NULL, v); }
    while (pcm.size() < limit) {
      DWORD fl = 0; IMFSample* s = 0; h = r->ReadSample(A, 0, 0, &fl, 0, &s); if (FAILED(h) || (fl & MF_SOURCE_READERF_ENDOFSTREAM)) { drop(s); break; }
      if (s) { IMFMediaBuffer* b = 0; if (SUCCEEDED(s->ConvertToContiguousBuffer(&b))) { BYTE* p = 0; DWORD len = 0; if (SUCCEEDED(b->Lock(&p, 0, &len))) { pcm.insert(pcm.end(), p, p+len); b->Unlock(); } drop(b); } drop(s); }
    }
    if (pcm.size() > limit) pcm.resize(limit);
  }
  if (w) CoTaskMemFree(w); drop(c); drop(t); drop(r); MFShutdown(); if (SUCCEEDED(co)) CoUninitialize();
  if (pcm.empty()) { logf("music: cannot read the file, %08x", (unsigned)h); return false; } return true;
}
void Music_Stop() { if (!out) return; waveOutReset(out); waveOutUnprepareHeader(out, &hdr, sizeof hdr); waveOutClose(out); out = 0; }
bool Music_Play(const std::wstring& f, int start) {
  Music_Stop(); if (!decode(f, start)) return false; MMRESULT e = waveOutOpen(&out, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL); if (e) { logf("music: output device %u", e); out = 0; return false; }
  hdr = {}; hdr.lpData = (LPSTR)pcm.data(); hdr.dwBufferLength = (DWORD)pcm.size(); hdr.dwFlags = WHDR_BEGINLOOP|WHDR_ENDLOOP; hdr.dwLoops = 99; waveOutPrepareHeader(out, &hdr, sizeof hdr); e = waveOutWrite(out, &hdr, sizeof hdr); logf("music: playing, %u", e); return !e;
}
