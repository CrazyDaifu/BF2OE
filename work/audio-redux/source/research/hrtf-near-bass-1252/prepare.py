"""Reconstruct pristine 1.25.2 + semantic LoopFix; optionally add near HRTF bass."""
from pathlib import Path
import argparse, hashlib, tarfile, subprocess, sys
p=argparse.ArgumentParser();p.add_argument('--near',action='store_true');p.add_argument('--source-root',type=Path);a=p.parse_args()
root=Path(__file__).resolve().parents[2]
source=a.source_root or root/'temp/hrtf-near-bass-1252/openal-soft-1.25.2'
if not a.near:
 archive=root/'research/upstream-1.25.2/source-1.25.2.tar.gz'
 assert hashlib.sha256(archive.read_bytes()).hexdigest()=='fb27e5839aa11f0e5b9d33756965291fad5d6909ab928ea1f796f4a1a6877894'
 assert not source.exists(), 'Use a fresh temporary source directory'
 with tarfile.open(archive) as t:t.extractall(source.parent,filter='data')
 subprocess.run([sys.executable,str(root/'loopfix/apply-source-loopfix.py'),str(source)],check=True)
else:
 def edit(file,old,new):
  path=source/file;text=path.read_text(encoding='utf-8');assert text.count(old)==1,(file,old)
  path.write_text(text.replace(old,new),encoding='utf-8',newline='\n')
 edit('core/voice.h','struct DirectParams {\n','struct DirectParams {\n    BiquadInterpFilter NearBass;\n    bool NearBassEnabled{};\n')
 edit('alc/alu.cpp','    DeviceBase *const device)\n{\n    static constexpr auto MonoMap',
      '    DeviceBase *const device, bool const attenuated = false)\n{\n    static constexpr auto MonoMap')
 edit('alc/alu.cpp','distance, spread, drygain, wetgain, sendslots, context->mParams, device);',
      'distance, spread, drygain, wetgain, sendslots, context->mParams, device, true);')
 edit('alc/alu.cpp','    const auto inv_samplerate = 1.0f / gsl::narrow_cast<float>(device->mSampleRate);', '''    /* BF2: common mono EQ before HRIR convolution leaves interaural cues intact.
     * Dedicated dry filter: EAX filters and auxiliary sends are not repurposed.
     * Interpolated coefficients also return continuously to unity at 12 metres.
     */
    auto const nearBass = attenuated && voice->mFlags.test(VoiceFlag::HasHrtf)
        && voice->mFmtChannels == FmtMono && !props.HeadRelative;
    auto const proximity = std::clamp((12.0f-distance)/9.0f, 0.0f, 1.0f);
    auto const weight = proximity*proximity*(3.0f-2.0f*proximity);
    for(auto &chan : voice->mChans)
    {
        chan.mDryParams.NearBassEnabled = nearBass;
        // Biquad shelf API takes half the final shelf dB gain.
        chan.mDryParams.NearBass.setParamsFromSlope(BiquadType::LowShelf,
            180.0f/static_cast<float>(device->mSampleRate),
            std::pow(10.0f, (nearBass ? 3.0f*weight : 0.0f)/20.0f), 1.0f);
    }

    const auto inv_samplerate = 1.0f / gsl::narrow_cast<float>(device->mSampleRate);''')
 edit('core/voice.cpp','            auto const samples = DoFilters(parms.LowPass, parms.HighPass, FilterBuf, samplespan,\n                mDirect.FilterActive);', '''            auto samples = DoFilters(parms.LowPass, parms.HighPass, FilterBuf, samplespan,
                mDirect.FilterActive);
            if(parms.NearBassEnabled)
            {
                parms.NearBass.process(samples, FilterBuf);
                samples = FilterBuf.first(samples.size());
            }
            else
                parms.NearBass.clear();''')
 print('Applied dedicated near HRTF dry shelf; no game files changed.')
