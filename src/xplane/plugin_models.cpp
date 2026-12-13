#include "plugin_models.hpp"

#include "plugin_runtime.hpp"
#include "plugin_settings.hpp"
#include "zoal_atc/gui/panel_paths.hpp"
#include "zoal_atc/tts/kokoro_synthesizer.hpp"
#include "zoal_atc/tts/voice_catalogue.hpp"

#include <algorithm>
#include <map>

namespace zoal_atc::xplane::plugin {

zoal_atc::stt::PromptHolder g_stt_prompt;
std::unique_ptr<zoal_atc::stt::Transcriber> g_transcriber;
// g_transcriber as whisper, so the panel can move it between GPU and CPU.
zoal_atc::stt::WhisperTranscriber *g_whisper = nullptr;
std::string g_stt_size = "small";
bool g_stt_on_cpu = false;
// The manifest's whisper model hearing the pilot this session. It is the
// chosen size's once that is on disk; until then it is the small model the
// release ships, and the chosen one is fetched for the next start.
std::string g_stt_model = zoal_atc::models::kSttModel;
// The controllers' voices. Without them nothing in the cockpit speaks, and
// every reply is acknowledged as not delivered.
std::unique_ptr<zoal_atc::tts::SynthesisQueue> g_synthesis;
// g_synthesis as the reply-receiver thread reads it. The voices can now
// arrive after that thread has started, made on the main thread, so it is
// published here once they exist; it outlives the receiver, which stops first.
std::atomic<zoal_atc::tts::SynthesisQueue *> g_synthesis_for_replies{nullptr};
// The models this build pins, made present off the main thread when they are
// missing or out of date, so X-Plane goes on loading while they download.
std::unique_ptr<zoal_atc::models::ModelProvisioner> g_models;

namespace {

std::map<std::string, int> g_model_progress_logged;
// The models g_models was given, in its order.
std::vector<std::string> g_provisioned_models;
std::string g_models_dir;
// The voices ship inside the plugin folder, under models/, beside whisper's
// model, whose file is the manifest's for the size the pilot chose.
constexpr const char *kTtsModelName = "kokoro-multi-lang-v1_0";
// The capability that tells the console this cockpit speaks the voice
// catalogue, so it may name any voice in it. A console never sends a number
// past the stock English voices to a client that did not declare it.
constexpr const char *kVoiceCatalogueCapability = "voice_catalogue_2";
// The same with voices 73-77, the Italian blends added later. Both are sent: an
// older console reads only the first and never names a voice past 72.
constexpr const char *kVoiceCatalogue3Capability = "voice_catalogue_3";

// load_stt makes the transcriber from whisper's model under `models`. The
// console learns the cockpit transcribes from local_stt in the hello.
void load_stt(const std::string &models, std::vector<std::string> *capabilities) {
  if (g_transcriber) {
    return;
  }
  const auto files = zoal_atc::models::files_of(zoal_atc::models::manifest(), g_stt_model);
  if (files.empty()) {
    log_line("the manifest has no whisper model " + g_stt_model);
    return;
  }
  const std::string model = zoal_atc::gui::join_path(models, files.front().path);
  const bool gpu = !g_stt_on_cpu;
  auto whisper = std::make_unique<zoal_atc::stt::WhisperTranscriber>(model, gpu);
  g_whisper = whisper.get();
  g_transcriber = std::move(whisper);
  if (g_transport_sink) {
    g_transport_sink->set_transcriber(g_transcriber.get(), &g_stt_prompt);
  }
  capabilities->push_back("local_stt");
  const std::string &device = zoal_atc::stt::WhisperTranscriber::gpu_name();
  log_line("push-to-talk is transcribed in the cockpit with " + model + " on " +
           (!gpu             ? std::string("the CPU, as chosen")
            : device.empty() ? std::string("the CPU: no GPU was found")
                             : "the GPU, " + device));
}

// load_tts makes the controllers' voices from Kokoro's model under `models`.
// The catalogue is made before the hello that declares it, because the hello
// is where the console learns it may ask for it. A folder it cannot be made
// in keeps the stock English voices, and says so.
void load_tts(const std::string &models, std::vector<std::string> *capabilities) {
  if (g_synthesis) {
    return;
  }
  const std::string voices = zoal_atc::gui::join_path(models, kTtsModelName);
  std::string why;
  const bool catalogue = zoal_atc::tts::prepare_catalogue(voices, &why);
  if (catalogue) {
    capabilities->push_back(kVoiceCatalogueCapability);
    capabilities->push_back(kVoiceCatalogue3Capability);
  } else {
    log_line("the voice catalogue could not be prepared (" + why +
             "); controllers speak in the stock English voices");
  }
  g_synthesis = std::make_unique<zoal_atc::tts::SynthesisQueue>(
      std::make_unique<zoal_atc::tts::KokoroSynthesizer>(voices, catalogue),
      zoal_atc::tts::KokoroSynthesizer::kDefaultSpeaker);
  g_synthesis_for_replies.store(g_synthesis.get());
  log_line("controllers speak in their own voices from " + voices);
}

} // namespace

void prepare_models(const std::string &models, std::vector<std::string> *capabilities) {
  g_models_dir = models;
  // A model is loaded now when it is already here and this build's, which
  // is a stat of each file, so its capability goes in the first hello.
  // Anything else is checked and fetched by the provisioner, off the main
  // thread, and loaded by the flight loop once it is ready.
  namespace models_ns = zoal_atc::models;
  const auto ready = [&](const std::string &model) {
    return models_ns::quick_ready(models, models_ns::files_of(models_ns::manifest(), model));
  };
  // A larger whisper the pilot chose is used once it is on disk. Until then
  // the small one the release ships hears them, and the chosen one is
  // fetched last, behind both models a flight needs, for the next start.
  const std::string chosen_stt = models_ns::stt_model_for(g_stt_size);
  g_stt_model = ready(chosen_stt) ? chosen_stt : std::string(models_ns::kSttModel);
  std::vector<std::string> pending_models;
  for (const std::string &model : {g_stt_model, std::string(models_ns::kTtsModel), chosen_stt}) {
    if (!ready(model) &&
        std::find(pending_models.begin(), pending_models.end(), model) == pending_models.end()) {
      pending_models.push_back(model);
    }
  }
  if (chosen_stt != g_stt_model) {
    log_line("whisper " + g_stt_size + " is not in " + models +
             " yet: it is downloaded in the background, and the small model hears you until "
             "the next start");
  }
  g_provisioned_models = pending_models;
  if (std::find(pending_models.begin(), pending_models.end(), g_stt_model) == pending_models.end()) {
    load_stt(models, capabilities);
  }
}

void finish_preparing_models(std::vector<std::string> *capabilities) {
  namespace models_ns = zoal_atc::models;
  const std::string &models = g_models_dir;
  const std::vector<std::string> &pending_models = g_provisioned_models;
  if (std::find(pending_models.begin(), pending_models.end(),
                std::string(models_ns::kTtsModel)) == pending_models.end()) {
    load_tts(models, capabilities);
  }
  if (!pending_models.empty()) {
    g_provisioned_models = pending_models;
    g_models = std::make_unique<models_ns::ModelProvisioner>(
        models, models_ns::manifest(), pending_models, models_ns::make_curl_fetcher());
    g_models->start();
    log_line("checking the models in " + models +
             " in the background; each is loaded once it is here and current");
  }
}

// service_models is the main-thread half of the provisioner: it logs what the
// worker did, loads each model the moment it is ready, and declares it to the
// console, which re-dials with the new hello.
void service_models() {
  if (!g_models) {
    return;
  }
  // Read before anything is drained: the worker says done only after its
  // last model and message, so everything it did is drained below.
  const bool finished = g_models->done();
  for (const std::string &message : g_models->take_messages()) {
    log_line("models: " + message);
  }
  for (const std::string &model : g_provisioned_models) {
    const auto status = g_models->status(model);
    if (status.state != zoal_atc::models::ModelStatus::State::Downloading || status.need_bytes == 0) {
      continue;
    }
    const int quarter = static_cast<int>(4 * status.have_bytes / status.need_bytes);
    auto &logged = g_model_progress_logged[model];
    if (quarter > logged) {
      logged = quarter;
      log_line("models: " + model + " " + zoal_atc::models::progress_text(status));
    }
  }
  const std::string models = g_models_dir;
  for (const std::string &model : g_models->take_ready()) {
    std::vector<std::string> capabilities;
    if (model == g_stt_model) {
      load_stt(models, &capabilities);
    } else if (model == zoal_atc::models::kTtsModel) {
      load_tts(models, &capabilities);
    } else {
      // The size the pilot chose, fetched while the small model hears them.
      log_line("models: whisper " + stt_size_of(model) +
               " is here and hears you from the next start");
    }
    for (std::string &capability : capabilities) {
      if (g_websocket) {
        g_websocket->add_capability(std::move(capability));
      }
    }
  }
  if (finished) {
    for (const std::string &model : g_provisioned_models) {
      const auto status = g_models->status(model);
      if (status.state == zoal_atc::models::ModelStatus::State::Failed) {
        log_line("models: " + model + " is not available (" + status.detail + "); " +
                 (model == g_stt_model                       ? "the console cannot hear this aircraft"
                  : model == zoal_atc::models::kTtsModel ? "no reply can be spoken"
                                                         : "the small whisper goes on hearing you") +
                 ". It is tried again at the next start.");
      }
    }
    g_models.reset();
  }
}

} // namespace zoal_atc::xplane::plugin
