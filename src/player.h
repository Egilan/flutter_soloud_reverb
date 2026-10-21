#pragma once

#ifndef PLAYER_H
#define PLAYER_H

#include "active_sound.h"
#include "audiobuffer/audiobuffer.h"
#include "audiobuffer/buffer.h"
#include "audiobuffer/metadata_ffi.h"
#include "enums.h"
#include "dsp/ducker.h"
#include "dsp/master_limiter.h"
#include "filters/filters.h"
#include "soloud/include/soloud.h"
#include "soloud/include/soloud_speech.h"
#include "soloud/src/backend/miniaudio/miniaudio.h"
#include "soloud_bus.h"

#include <atomic>
#include <condition_variable>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct PlaybackDevice
{
  // Owns its name: the `ma_device_info` array it is built from belongs to the
  // miniaudio context and dies with it.
  std::string name;
  unsigned int isDefault;
  unsigned int id;
  ma_device_id deviceId; // Store the actual device ID, not just the index
};

class Player
{
public:
  Player();
  ~Player();

  /// @brief Initialize the player. Must be called before any other player
  /// functions.
  PlayerErrors init(unsigned int sampleRate, unsigned int bufferSize,
                    unsigned int channels, int deviceID = -1,
                    bool lowLatency = true);

  /// @brief Change the playback device.
  PlayerErrors changeDevice(int deviceID);

  /// @brief Enumerate the OS playback devices.
  ///
  /// Static because it reads no player state: it spins up its own local
  /// `ma_context` and tears it down before returning. Callers must be able to
  /// enumerate devices while the engine is being created or destroyed on
  /// another thread, so this must not depend on the lifetime of the global
  /// `player` instance nor take the lifecycle lock (which an in-flight
  /// `init()` can hold for the whole audio-device startup).
  static std::vector<PlaybackDevice> listPlaybackDevices();

  /// @brief Set a function callback triggered when a voice is stopped/ended.
  void setVoiceEndedCallback(void (*voiceEndedCallback)(unsigned int *));

  /// @brief Set a function callback triggered when the state of the player
  /// changes.
  void setStateChangedCallback(void (*stateChangedCallback)(unsigned int));

  /// @brief Must be called when there is no more need of the player or when
  /// closing the app.
  void dispose();

  /// @brief Return true if the player has been initialized.
  bool isInited();

  /// @brief Return the active sounds.
  int getSoundsCount();

  /// @brief Returns human readable string of an error.
  const std::string getErrorString(PlayerErrors errorCode) const;

  /// @brief Load a new sound to be played once or multiple times later.
  /// @param completeFileName the complete file path + file name.
  /// @param loadIntoMem if true Soloud::wav will be used which loads
  /// all raw audio data into memory. This will be useful when
  /// the audio is short, ie for game sounds, mainly used to prevent
  /// gaps or lags when starting a sound (less CPU, more memory allocated).
  /// (https://solhsa.com/soloud/wav.html)
  /// If false, the audio data is loaded from the given file when
  /// needed (more CPU less memory allocated).
  /// (https://solhsa.com/soloud/wavstream.html)
  /// @param hash return the hash of the sound.
  /// @return Returns [PlayerErrors.SO_NO_ERROR] if success
  ///
  /// NOTE: non-standard OGG files with custom headers may fail to decode
  /// depending on the codec backend used.
  PlayerErrors loadFile(const std::string &completeFileName,
                        const bool loadIntoMem, unsigned int *hash);

  /// @brief Load a new sound stored into [mem] to be played once or multiple
  /// times later.
  PlayerErrors loadMem(const std::string &uniqueName, unsigned char *mem,
                       int length, bool loadIntoMem, unsigned int &hash);

  /// @brief Set up an audio stream.
  PlayerErrors
  setBufferStream(unsigned int &hash, unsigned long maxBufferSize,
                  BufferingType bufferingType, SoLoud::time bufferingTimeNeeds,
                  PCMformat pcmFormat = {44100, 2, 4, PCM_F32LE},
                  dartOnBufferingCallback_t onBufferingCallback = nullptr,
                  dartOnMetadataCallback_t onMetadataCallback = nullptr);

  /// @brief Resets the buffer of the data stream.
  PlayerErrors resetBufferStream(unsigned int hash);

  /// @brief Set the mp3 and Flac buffer icy meta int.
  PlayerErrors setBufferIcyMetaInt(unsigned int hash, int icyMetaInt);

  /// @brief Get the time consumed by the data stream of type
  /// `BufferingType.RELEASED`.
  PlayerErrors getStreamTimeConsumed(unsigned int hash, float *timeConsumed);

  /// @brief Add a chunk of audio data to the buffer stream.
  /// @param hash the hash of the sound.
  /// @param data the audio data to add.
  /// @param aDataLen the length of [data].
  /// @return Returns [PlayerErrors.SO_NO_ERROR] if success.
  PlayerErrors addAudioDataStream(unsigned int hash, const unsigned char *data,
                                  unsigned int aDataLen);

  /// @brief Set the end of the buffer data stream.
  /// @param hash the hash of the sound.
  /// @return Returns [PlayerErrors.SO_NO_ERROR] if success.
  PlayerErrors setDataIsEnded(unsigned int hash);

  /// @brief Set up a pull-based audio stream.
  /// @param hash return the hash of the sound.
  /// @param bufferSizeBytes the decoded circular buffer size in bytes.
  /// @param bufferTriggerPosition normalized fraction in `[0.0, 1.0]` that
  /// controls when the engine requests more data.
  /// @param sampleRate the sample rate of the decoded audio.
  /// @param channels the number of channels.
  /// @param format the audio format (PCM variants or AUTO).
  /// @param audioSizeBytes total encoded or PCM file size in bytes.
  /// @param onBufferingCallback callback for buffering events.
  /// @param onMetadataCallback callback for metadata events.
  /// @param onMoreDataIsNeededCallback callback for pull data requests.
  /// @param onAudioDurationCallback callback for total duration.
  PlayerErrors setPullBufferStream(
      unsigned int &hash, unsigned int bufferSizeBytes,
      double bufferTriggerPosition, unsigned int sampleRate,
      unsigned int channels, BufferType format, uint64_t audioSizeBytes,
      dartOnBufferingCallback_t onBufferingCallback,
      dartOnMetadataCallback_t onMetadataCallback,
      dartOnMoreDataIsNeededCallback_t onMoreDataIsNeededCallback,
      dartOnAudioDurationCallback_t onAudioDurationCallback = nullptr);

  /// @brief Resets the pull buffer stream.
  /// @param hash the hash of the sound.
  PlayerErrors resetPullBufferStream(unsigned int hash);

  /// @brief Add a chunk of audio data to the pull buffer stream.
  /// @param hash the hash of the sound.
  /// @param data the audio data to add.
  /// @param aDataLen the length of [data].
  /// @param offset the byte offset of this chunk in the original stream, or 0
  /// for the next sequential chunk.
  PlayerErrors addPullBufferDataStream(unsigned int hash,
                                       const unsigned char *data,
                                       unsigned int aDataLen,
                                       uint64_t offset);

  /// @brief Get the current decoded buffer time range for a pull buffer stream.
  /// @param hash the hash of the sound.
  /// @param startTime returns the start time in seconds of the decoded buffer.
  /// @param endTime returns the end time in seconds of the decoded buffer.
  /// @return Returns [PlayerErrors.SO_NO_ERROR] if success.
  PlayerErrors getPullBufferTimeRange(unsigned int hash,
                                       double *startTime,
                                       double *endTime);

  /// @brief Get the current buffer size in bytes of this sound with hash
  /// [hash].
  /// @param hash the hash of the stream sound.
  /// @param sizeInBytes return the size in bytes.
  /// @return Returns [PlayerErrors.SO_NO_ERROR] if success.
  PlayerErrors getBufferSize(unsigned int hash, unsigned int *sizeInBytes);

  /// @brief Load a new sound which will be generated by the given params.
  PlayerErrors loadWaveform(int waveform, bool superWave, float scale,
                            float detune, unsigned int &hash);

  /// @brief Load a LibPD audio source for real-time DSP processing.
  PlayerErrors loadLibPDSource(unsigned int sampleRate, unsigned int channels,
                               unsigned int &hash);

  /// @brief If this sound is you can change the scale at runtime.
  void setWaveformScale(unsigned int soundHash, float newScale);

  /// @brief If this sound is you can change the detune at runtime.
  void setWaveformDetune(unsigned int soundHash, float newDetune);

  /// @brief Set the frequency of the given sound.
  void setWaveformFreq(unsigned int soundHash, float newFreq);

  /// @brief Set the given sound as a super wave.
  void setWaveformSuperwave(unsigned int soundHash, bool superwave);

  /// @brief Set a waveform type to the given sound.
  void setWaveform(unsigned int soundHash, int newWaveform);

  /// @brief Make sure the output audio device is running.
  ///
  /// The OS can stop the device without notifying us (an interruption, the
  /// Control Center on iOS, a device change, ...) and every operation that
  /// needs to produce sound must therefore resume it first. This is the
  /// single place where the result of `soloud.resume()` is inspected.
  /// @return [noError] if the device is running, [backendNotInited] if the
  /// engine is not initialized, [audioDeviceFailedToStart] if the device
  /// could not be started.
  PlayerErrors ensureAudioDeviceStarted();

  /// @brief Switch pause state for an already loaded sound identified by
  /// [handle].
  /// @param handle the sound handle
  /// @return [noError] if success, [backendNotInited] if the engine is not
  /// initialized, [soundHandleNotFound] if [handle] is not valid,
  /// [audioDeviceFailedToStart] if unpausing could not start the device.
  PlayerErrors pauseSwitch(unsigned int handle);

  /// @brief Pause or unpause already loaded sound identified by [handle].
  /// @param handle the sound handle.
  /// @param pause whether this sound should be paused or not.
  /// @param isUserAction true if this pause/unpause comes from the user
  /// (Dart setPause/pauseSwitch). Automatic buffering pauses pass false so
  /// they do not flip the user-paused flag.
  /// @return [noError] if success, [backendNotInited] if the engine is not
  /// initialized, [soundHandleNotFound] if [handle] is not valid,
  /// [audioDeviceFailedToStart] if unpausing could not start the device. When
  /// the device cannot be started the voice is left paused.
  PlayerErrors setPause(unsigned int handle, bool pause,
                        bool isUserAction = true);

  /// @brief Schedule a deferred pause of the audio device. If no voices
  /// remain active after a short delay, the engine is paused. Requests are
  /// coalesced so that a burst of stop/pause calls results in a single
  /// background pause, giving the audio backend and OS time to stabilize the
  /// audio session (e.g. Control Center on iOS).
  void pauseEngine();

  /// @brief Gets the pause state.
  bool getPause(unsigned int handle);

  /// @brief Set a sound's relative play speed.
  void setRelativePlaySpeed(unsigned int handle, float speed);

  /// @brief Get a sound's relative play speed.
  float getRelativePlaySpeed(unsigned int handle);

  /// @brief Gets the approximate volume for output per output channel.
  float getApproximateVolume(unsigned int channel);

  /// @brief Play already loaded sound identified by [soundHash].
  /// @param soundHash the unique hash of the sound to play.
  /// @param volume 1.0f full volume.
  /// @param pan 0.0f centered.
  /// @param paused 0 not pause.
  /// @param looping whether to start the sound in looping state.
  /// @param loopingStartAt If looping is enabled, the loop point is, by
  /// default, the start of the stream. The loop start point can be set with
  /// this parameter.
  /// @param loopingEndAt If greater than zero, loop before this time. Zero
  /// uses the natural end of the stream.
  /// @return the handle of the sound, 0 if error.
  PlayerErrors play(unsigned int soundHash, unsigned int &handle,
                    unsigned int busId = 0,
                    float volume = 1.0f, float pan = 0.0f, bool paused = false,
                    bool looping = false, double loopingStartAt = 0.0,
                    double loopingEndAt = 0.0);

  /// @brief Variant of [play] that takes an additional parameter, the time
  /// offset for the sound.
  ///
  /// While the vanilla [play] tries to play sounds as soon as possible,
  /// [playClocked] will delay the start of sounds so that rapidly launched
  /// sounds don't all get clumped to the start of the next outgoing sound
  /// buffer.
  /// @param soundHash the unique hash of the sound to play.
  /// @param handle the handle of this new sound.
  /// @param soundTime your app's "physics time", in seconds. SoLoud will use
  /// that time (as well as the time previously used) to calculate the delay
  /// between two sound effects.
  /// @param busId the bus ID to play the sound on. 0 means the main engine.
  /// @param volume 1.0f full volume.
  /// @param pan 0.0f centered.
  /// @return the error if any and the [handle] of this new sound.
  PlayerErrors playClocked(unsigned int soundHash, unsigned int &handle,
                           double soundTime, unsigned int busId = 0,
                           float volume = 1.0f, float pan = 0.0f);

  /// @brief Set the number of samples to delay before starting to play
  /// a sound.
  ///
  /// This is used internally by [playClocked]. In the unlikely event that
  /// you may want to use it manually, it's available here. Note that calling
  /// this on a "live" voice will cause silence to be inserted at the start
  /// of the next audio buffer.
  /// @param handle handle of the sound.
  /// @param samples the number of samples to delay the sound with.
  void setDelaySamples(unsigned int handle, unsigned int samples);

  /// @brief Get the current stream time of a voice, in seconds.
  /// @param handle handle of the sound.
  /// @return the stream time in seconds. 0 if [handle] is invalid.
  double getStreamTime(unsigned int handle);

  /// @brief Reset the clock used by [playClocked] and [play3dClocked] to the
  /// state as if they were never called.
  ///
  /// The next clocked play will anchor the caller's "physics time" to the
  /// audio clock again (leading by two output buffers).
  void resetStreamTime();

  /// @brief Get the engine's global stream time, in seconds.
  ///
  /// This is the clock the mixer advances at the start of every output
  /// buffer and the time base used by [playScheduled], [stopScheduled] and
  /// [fadeScheduled]. It only advances while the audio device is mixing.
  /// @return the engine time in seconds.
  double getEngineTime();

  /// @brief Start playing a sound at an absolute engine time (see
  /// [getEngineTime]), with sample accuracy.
  ///
  /// Unlike [playClocked] there is no anchor and no re-anchor guard, so
  /// sounds can be scheduled arbitrarily far in the future. A time in the
  /// past plays as soon as possible.
  /// @param soundHash the unique hash of the sound to play.
  /// @param handle the handle of this new sound.
  /// @param atTime the absolute engine time, in seconds, at which the sound
  /// should start.
  /// @param duration if greater than zero, the sound is automatically
  /// stopped at [atTime] + [duration].
  /// @param busId the bus ID to play the sound on. 0 means the main engine.
  /// @param volume 1.0f full volume.
  /// @param pan 0.0f centered.
  /// @return the error if any and the [handle] of this new sound.
  PlayerErrors playScheduled(unsigned int soundHash, unsigned int &handle,
                             double atTime, double duration = 0.0,
                             unsigned int busId = 0,
                             float volume = 1.0f, float pan = 0.0f);

  /// @brief Stop a sound at an absolute engine time (see [getEngineTime]).
  ///
  /// A time in the past stops the sound immediately.
  /// @param handle handle of the sound.
  /// @param atTime the absolute engine time, in seconds, at which the sound
  /// should stop.
  void stopScheduled(unsigned int handle, double atTime);

  /// @brief Fade the volume of a sound starting at an absolute engine time
  /// (see [getEngineTime]).
  ///
  /// The fade goes from the volume the sound has at call time to [to] over
  /// [fadeTime] seconds. If [thenStop] is true, the sound is stopped when
  /// the fade ends (at [atTime] + [fadeTime]).
  /// @param handle handle of the sound.
  /// @param atTime the absolute engine time, in seconds, at which the fade
  /// should start. A time in the past starts the fade immediately.
  /// @param to the ending volume of the fade.
  /// @param fadeTime the duration of the fade, in seconds.
  /// @param thenStop whether to stop the sound when the fade ends.
  void fadeScheduled(unsigned int handle, double atTime, float to,
                     double fadeTime, bool thenStop);

  /// @brief Stop already loaded sound identified by [handle] and clear it.
  /// @param handle handle of the sound.
  /// @return [noError] if success, [backendNotInited] if the engine is not
  /// initialized, [soundHandleNotFound] if [handle] is not valid.
  PlayerErrors stop(unsigned int handle);

  /// @brief Remove the unique [handle] form the list of internal sounds.
  void removeHandle(unsigned int handle);

  /// @brief Stop all handles of the already loaded sound identified by
  /// [soundHash] and clear it.
  void disposeSound(unsigned int soundHash);

  /// @brief Dispose all sounds already loaded.
  void disposeAllSound();

  /// @brief Clear every native->Dart callback pointer held by the player.
  void clearDartCallbackRegistrations();

  /// @brief Ask whether a sound is set to loop or not.
  bool getLooping(unsigned int handle);

  /// @brief This function can be used to set a sample to play on repeat.
  void setLooping(unsigned int handle, bool enable);

  /// @brief Get sound loop point value.
  double getLoopPoint(unsigned int handle);

  /// @brief Set sound loop point value.
  void setLoopPoint(unsigned int handle, double time);

  /// @brief Get the sound loop end point value.
  /// @param handle handle of the sound.
  /// @return the time in seconds, or zero for the natural stream end.
  double getLoopEndPoint(unsigned int handle);

  /// @brief Set the sound loop end point value.
  /// @param handle handle of the sound.
  /// @param time in seconds, or zero to use the natural stream end.
  void setLoopEndPoint(unsigned int handle, double time);

  /// @brief Speech the given text.
  PlayerErrors textToSpeech(const std::string &textToSpeech,
                            unsigned int &handle);

  /// @brief Enable or disable visualization.
  void setVisualizationEnabled(bool enabled);

  /// @brief Returns true if the visualization is enabled.
  bool isVisualizationEnabled();

  /// @brief Calculates FFT of the currently playing sound.
  float *calcFFT(bool *isTheSameAsBefore);

  /// @brief Gets 256 samples of the currently playing sound.
  float *getWave(bool *isTheSameAsBefore);

  /// @brief get the sound length in seconds.
  double getLength(unsigned int soundHash);

  /// @brief Seek playing in seconds.
  PlayerErrors seek(SoLoud::handle handle, float time);

  /// @brief Get current sound position in seconds.
  double getPosition(SoLoud::handle handle);

  /// @brief Get current global volume.
  float getGlobalVolume();

  /// @brief Set the global volume for all the sounds.
  void setGlobalVolume(float volume);

  /// @brief Get current [handle] volume.
  float getVolume(SoLoud::handle handle);

  /// @brief Set the [handle] volume.
  void setVolume(SoLoud::handle handle, float volume);

  /// @brief Get a sound's current pan setting.
  float getPan(SoLoud::handle handle);

  /// @brief Set a sound's current pan setting.
  void setPan(SoLoud::handle handle, float pan);

  /// @brief Set the left/right volumes directly.
  void setPanAbsolute(SoLoud::handle handle, float panLeft, float panRight);

  /// @brief Check if a handle is still valid.
  bool isValidHandle(SoLoud::handle handle);

  /// @brief Return the number of active voices summing up all the handles of
  /// each sound.
  unsigned int getActiveVoiceCount_internal();

  /// @brief Returns the number of concurrent sounds that are playing a specific
  /// audio source.
  int countAudioSource(unsigned int soundHash);

  /// @brief Returns the number of voices the application has told SoLoud to
  /// play.
  unsigned int getVoiceCount();

  /// @brief Get a sound's protection state.
  bool getProtectVoice(SoLoud::handle handle);

  /// @brief Set a sound's protection state.
  void setProtectVoice(SoLoud::handle handle, bool protect);

  /// @brief Set the inaudible behavior of a live sound.
  void setInaudibleBehavior(SoLoud::handle handle, bool mustTick, bool kill);

  /// @brief Get the current maximum active voice count.
  unsigned int getMaxActiveVoiceCount();

  /// @brief set the current maximum active voice count.
  void setMaxActiveVoiceCount(unsigned int maxVoiceCount);

  /// @brief Find a sound by its handle.
  ActiveSound *findByHandle(SoLoud::handle handle);

  /// @brief Find a sound by its handle.
  ActiveSound *findByHash(unsigned int hash);

  /////////////////////////////////////////
  /// voice groups
  /////////////////////////////////////////

  unsigned int createVoiceGroup();
  void destroyVoiceGroup(SoLoud::handle handle);
  void addVoiceToGroup(SoLoud::handle voiceGroupHandle,
                       SoLoud::handle voiceHandle);
  bool isVoiceGroup(SoLoud::handle handle);
  bool isVoiceGroupEmpty(SoLoud::handle handle);

  /////////////////////////////////////////
  /// faders & oscillators
  /////////////////////////////////////////

  void fadeGlobalVolume(float to, float time);
  void fadeVolume(SoLoud::handle handle, float to, float time);
  void fadePan(SoLoud::handle handle, float to, float time);
  void fadeRelativePlaySpeed(SoLoud::handle handle, float to, float time);
  void schedulePause(SoLoud::handle handle, float time);

  /// @brief After specified time, pause the channel.
  /// @param handle the sound handle.
  /// @param time the time in seconds to pause.
  void scheduleStop(SoLoud::handle handle, float time);
  void oscillateVolume(SoLoud::handle handle, float from, float to, float time);
  void oscillatePan(SoLoud::handle handle, float from, float to, float time);
  void oscillateRelativePlaySpeed(SoLoud::handle handle, float from, float to,
                                  float time);
  void oscillateGlobalVolume(float from, float to, float time);

  /////////////////////////////////////////
  /// 3D audio
  /////////////////////////////////////////

  void update3dAudio();

  /// @brief play3d() is the 3d version of the play() call.
  /// @param looping whether to start the sound in looping state.
  /// @param loopingStartAt If looping is enabled, the loop point is, by
  /// default, the start of the stream. The loop start point can be set with
  /// this parameter.
  /// @param loopingEndAt If greater than zero, loop before this time. Zero
  /// uses the natural end of the stream.
  /// @return the handle of the sound, 0 if error.
  PlayerErrors play3d(unsigned int soundHash, unsigned int &handle, float posX,
                      float posY, float posZ, float velX = 0.0f,
                      float velY = 0.0f, float velZ = 0.0f, float volume = 1.0f,
                      bool paused = 0, unsigned int busId = 0,
                      bool looping = false, double loopingStartAt = 0.0,
                      double loopingEndAt = 0.0);

  /// @brief play3dClocked() is the 3d version of the playClocked() call.
  ///
  /// Instead of panning like with the "2d" version of the call, the 3d
  /// version requires 3d position and optionally velocity vector. Like its
  /// 2d version, this one delays the start of the sound based on the
  /// [soundTime] parameter, so that firing off sounds rapidly won't cause
  /// the sounds to "clump" together at the start of the next sound buffer.
  /// @param soundHash the unique hash of the sound to play.
  /// @param handle the handle of this new sound.
  /// @param soundTime your app's "physics time", in seconds.
  /// @param posX, posY, posZ the audio source position coordinates.
  /// @param velX, velY, velZ the audio source velocity.
  /// @param volume 1.0f full volume.
  /// @param busId the bus ID to play the sound on. 0 means the main engine.
  /// @return the error if any and the [handle] of this new sound.
  PlayerErrors play3dClocked(unsigned int soundHash, unsigned int &handle,
                             double soundTime, float posX, float posY,
                             float posZ, float velX = 0.0f, float velY = 0.0f,
                             float velZ = 0.0f, float volume = 1.0f,
                             unsigned int busId = 0);

  void set3dSoundSpeed(float speed);
  float get3dSoundSpeed();

  void set3dListenerParameters(float posX, float posY, float posZ, float atX,
                               float atY, float atZ, float upX, float upY,
                               float upZ, float velocityX, float velocityY,
                               float velocityZ);
  void set3dListenerPosition(float posX, float posY, float posZ);
  void set3dListenerAt(float atX, float atY, float atZ);
  void set3dListenerUp(float upX, float upY, float upZ);
  void set3dListenerVelocity(float velocityX, float velocityY, float velocityZ);

  void set3dSourceParameters(unsigned int handle, float posX, float posY,
                             float posZ, float velocityX, float velocityY,
                             float velocityZ);
  void set3dSourcePosition(unsigned int handle, float posX, float posY,
                           float posZ);
  void set3dSourceVelocity(unsigned int handle, float velocityX,
                           float velocityY, float velocityZ);
  void set3dSourceMinMaxDistance(unsigned int handle, float minDistance,
                                 float maxDistance);
  void set3dSourceAttenuation(unsigned int handle,
                              unsigned int attenuationModel,
                              float attenuationRolloffFactor);
  void set3dSourceDopplerFactor(unsigned int handle, float dopplerFactor);

  /////////////////////////////////////////
  /// Mixing Bus
  /// https://solhsa.com/soloud/mixbus.html
  /////////////////////////////////////////

  unsigned int createBus();
  void destroyBus(unsigned int busId);
  /// @brief Play the bus itself on the main SoLoud engine so it becomes
  /// audible.
  /// @param busId the bus ID returned by `createBus()`.
  /// @param volume playback volume (1.0 = full).
  /// @param paused whether to start paused.
  /// @param handle set to the voice handle of the bus, or zero on error.
  /// @return [noError] if success, [backendNotInited] if the engine is not
  /// initialized, [busIdNotFound] if [busId] is unknown,
  /// [audioDeviceFailedToStart] if the output device could not be started
  /// (only checked when [paused] is false), [failedToStartPlayback] if no
  /// voice could be created.
  PlayerErrors busPlayOnEngine(unsigned int busId, float volume, bool paused,
                               unsigned int &handle);
  int busSetChannels(unsigned int busId, unsigned int channels);
  void busSetVisualizationEnable(unsigned int busId, bool enable);
  float *busCalcFFT(unsigned int busId);
  float *busGetWave(unsigned int busId);
  float busGetApproximateVolume(unsigned int busId, unsigned int channel);
  void busAnnexSound(unsigned int busId, unsigned int voiceHandle);
  unsigned int busGetActiveVoiceCount(unsigned int busId);
  BusData *findBusData(unsigned int busId);

  // Fork-specific bus methods: filter management and 3D playback on bus
  PlayerErrors playOnBus(unsigned int busId, unsigned int soundHash,
                         unsigned int &handle, float volume = 1.0f,
                         float pan = 0.0f, bool paused = false,
                         bool looping = false, double loopingStartAt = 0.0);

  PlayerErrors play3dOnBus(unsigned int busId, unsigned int soundHash,
                           unsigned int &handle, float posX, float posY,
                           float posZ, float velX = 0.0f, float velY = 0.0f,
                           float velZ = 0.0f, float volume = 1.0f,
                           bool paused = false, bool looping = false,
                           double loopingStartAt = 0.0);

  void setBusVolume(unsigned int busId, float volume);
  PlayerErrors addBusFilter(unsigned int busId, FilterType filterType);
  PlayerErrors removeBusFilter(unsigned int busId, FilterType filterType);
  void setBusFilterParameter(unsigned int busId, FilterType filterType,
                             int attributeId, float value);
  float getBusFilterParameter(unsigned int busId, FilterType filterType,
                              int attributeId);
  PlayerErrors loadBusConvolutionIR(unsigned int busId, const char *irPath);
  void annexSoundToBus(unsigned int busId, unsigned int voiceHandle);

  /////////////////////////////////////////
  /// DSP: per-bus metering, sidechain ducker, master brickwall limiter
  /// See docs/DSP_Metering_Ducking_Limiter.md
  /////////////////////////////////////////

  // Metering (linear amplitude; Dart converts to dBFS).
  float getBusPeak(unsigned int busId);
  float getBusRms(unsigned int busId);
  void setBusMeterHold(float holdSeconds, float decayDbPerSec);
  void setBusMeterBypass(unsigned int busId, bool bypass);

  // Ducker.
  void setDuckerKeyBus(unsigned int busId); // 0 = disable
  void setDuckerParams(float thresholdDb, float ratio, float kneeDb,
                       float attackSec, float releaseSec, float maxDepthDb);
  void setDuckerBypass(bool bypass);
  void setBusDuckOptOut(unsigned int busId, bool optOut);
  float getDuckerKeyEnvelope();

  // Master limiter.
  void setLimiterParams(float ceilingDb, float lookaheadMs, float releaseSec);
  void setLimiterBypass(bool bypass);
  float getLimiterGainReduction();

  /// Global DSP units. Ducker is shared by all buses (via BusDsp::ducker);
  /// the limiter runs on the master mix bus via Soloud::mMasterDspHook.
  fsdsp::Ducker ducker;
  fsdsp::MasterLimiter limiter;

  /// Trampoline registered as Soloud::mMasterDspHook (ctx = &limiter).
  static void masterDspTrampoline(void *ctx, float *buffer,
                                  unsigned int samples, unsigned int stride,
                                  unsigned int channels);

public:
  /// all the sounds loaded
  std::vector<std::unique_ptr<ActiveSound>> sounds;

  /// true when the backend is initialized
  std::atomic<bool> mInited;

  /// main SoLoud engine
  SoLoud::Soloud soloud;

  /// speech object
  SoLoud::Speech speech;

  /// Global filters
  Filters mFilters;

  unsigned int mSampleRate;

  unsigned int mChannels;

private:
  std::mutex remove_handle_mutex;
  mutable std::recursive_mutex sounds_mutex; // Protects the sounds vector (recursive to avoid deadlock in destructors)
  unsigned int mBufferSize;

  std::map<unsigned int, BusData> busMap;
  unsigned int busIdCounter = 0;

  // Background scheduler for deferred engine pause. Started lazily on
  // init() and stopped on dispose() so that the global Player object can
  // be recreated by bindings.cpp without leaving a stray background thread.
  static constexpr unsigned int kPauseEngineDelayMs = 500;
  std::thread mPauseThread;
  std::mutex mPauseMutex;
  std::condition_variable mPauseCv;
  std::atomic<bool> mPauseRequested{false};
  std::atomic<bool> mStopPauseThread{false};
  bool mPauseThreadRunning = false;

  void pauseEngineScheduler();
  void startPauseEngineScheduler();
  void stopPauseEngineScheduler();
};

#endif // PLAYER_H
