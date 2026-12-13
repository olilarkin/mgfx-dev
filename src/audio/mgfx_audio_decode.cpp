#include "mgfx_audio_decode.h"

#include <algorithm>
#include <sstream>

#include "choc/audio/choc_AudioFileFormat_WAV.h"
#include "choc/audio/choc_AudioFileFormat_MP3.h"
#include "choc/audio/choc_AudioFileFormat_Ogg.h"
#include "choc/audio/choc_AudioFileFormat_FLAC.h"

namespace mgfx {
namespace audio {

namespace {

AudioData decodeWithChocFormat(choc::audio::AudioFileFormat& format,
                               const void* data, size_t size) {
    auto stream = std::make_shared<std::istringstream>(
        std::string(reinterpret_cast<const char*>(data), size),
        std::ios::binary);

    auto reader = format.createReader(stream);
    if (!reader) return AudioData{};

    auto& props = reader->getProperties();
    auto buffer = reader->readEntireStream<float>();
    auto numChannels = buffer.getNumChannels();
    auto numFrames = buffer.getNumFrames();
    if (numChannels == 0 || numFrames == 0) return AudioData{};

    AudioData result;
    result.channels = static_cast<int>(numChannels);
    result.sampleRate = static_cast<int>(props.sampleRate);
    result.samples.resize(static_cast<size_t>(numFrames) * numChannels);

    // Interleave channels (CHOC uses separate channel arrays)
    auto view = buffer.getView();
    for (choc::buffer::FrameCount frame = 0; frame < numFrames; ++frame) {
        for (choc::buffer::ChannelCount ch = 0; ch < numChannels; ++ch) {
            result.samples[frame * numChannels + ch] = view.getSample(ch, frame);
        }
    }

    result.duration = static_cast<float>(numFrames) / static_cast<float>(props.sampleRate);
    return result;
}

} // namespace

AudioData decodeWAV(const void* data, size_t size) {
    choc::audio::WAVAudioFileFormat<false> format;
    return decodeWithChocFormat(format, data, size);
}

AudioData decodeMP3(const void* data, size_t size) {
    choc::audio::MP3AudioFileFormat format;
    return decodeWithChocFormat(format, data, size);
}

AudioData decodeOGG(const void* data, size_t size) {
    choc::audio::OggAudioFileFormat<false> format;
    return decodeWithChocFormat(format, data, size);
}

AudioData decodeFLAC(const void* data, size_t size) {
    choc::audio::FLACAudioFileFormat<false> format;
    return decodeWithChocFormat(format, data, size);
}

AudioData decode(const void* data, size_t size, std::string_view extension) {
    // Convert extension to lowercase for comparison
    std::string ext(extension);
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return std::tolower(c); });

    if (ext == ".wav") {
        return decodeWAV(data, size);
    }
    if (ext == ".mp3") {
        return decodeMP3(data, size);
    }
    if (ext == ".ogg") {
        return decodeOGG(data, size);
    }
    if (ext == ".flac") {
        return decodeFLAC(data, size);
    }

    return AudioData{};  // Unsupported format
}

} // namespace audio
} // namespace mgfx
