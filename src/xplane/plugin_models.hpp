#ifndef ZOAL_ATC_XPLANE_PLUGIN_MODELS_HPP
#define ZOAL_ATC_XPLANE_PLUGIN_MODELS_HPP

#include "zoal_atc/models/model_provisioner.hpp"
#include "zoal_atc/stt/transcriber.hpp"
#include "zoal_atc/stt/whisper_transcriber.hpp"
#include "zoal_atc/tts/synthesis.hpp"

#include <atomic>
#include <memory>
#include <string>
#include <vector>

// Whisper, which hears the pilot, and Kokoro, the controllers' voices: loaded
// at startup when they are on disk, otherwise fetched in the background and
// loaded by the flight loop once they are.
namespace zoal_atc::xplane::plugin {

// The prompt the console sent for transcribing this flight's push-to-talk, and
// the transcriber that uses it when the plugin was built with one and the model
// loaded. Without it every push-to-talk turn is cancelled.
extern zoal_atc::stt::PromptHolder g_stt_prompt;
extern std::unique_ptr<zoal_atc::stt::Transcriber> g_transcriber;
// g_transcriber as whisper, so the panel can move it between GPU and CPU.
extern zoal_atc::stt::WhisperTranscriber *g_whisper;
// The pilot's whisper (x-z7a/zoal-atc#66): stt_model and stt_device in
// zoal_atc.cfg. The size is chosen at startup and used for the whole session;
// the device can be changed in flight.
extern std::string g_stt_size;
extern bool g_stt_on_cpu;
// The manifest's whisper model hearing the pilot this session.
extern std::string g_stt_model;
// The controllers' voices. Without them nothing in the cockpit speaks, and
// every reply is acknowledged as not delivered.
extern std::unique_ptr<zoal_atc::tts::SynthesisQueue> g_synthesis;
// g_synthesis as the reply-receiver thread reads it.
extern std::atomic<zoal_atc::tts::SynthesisQueue *> g_synthesis_for_replies;
// The provisioner, while it has work; reset to stop a download.
extern std::unique_ptr<zoal_atc::models::ModelProvisioner> g_models;

// Startup, before the hello: picks the whisper model and loads it if it is
// already on disk, adding its capability. Remembers what must be fetched.
void prepare_models(const std::string &models_dir, std::vector<std::string> *capabilities);
// Startup, after prepare_models: loads the voices if they are on disk and
// starts fetching whatever was missing.
void finish_preparing_models(std::vector<std::string> *capabilities);
// Each flight loop: loads what the provisioner finished and declares it.
void service_models();

} // namespace zoal_atc::xplane::plugin

#endif
