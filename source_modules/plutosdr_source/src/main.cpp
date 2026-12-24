#include <utils/flog.h>
#include <module.h>
#include <gui/gui.h>
#include <signal_path/signal_path.h>
#include <core.h>
#include <gui/style.h>
#include <gui/smgui.h>
#include <iio.h>
#include <ad9361.h>
#include <utils/optionlist.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <regex>
#include <vector>

#define CONCAT(a, b) ((std::string(a) + b).c_str())

SDRPP_MOD_INFO{
    /* Name:            */ "plutosdr_source",
    /* Description:     */ "PlutoSDR source module for SDR++",
    /* Author:          */ "Ryzerth",
    /* Version:         */ 0, 2, 0,
    /* Max instances    */ 1
};

ConfigManager config;

const std::vector<const char*> deviceWhiteList = {
    "PLUTO",
    "ANTSDR",
    "SDR",
    "sdr",
    "AD9361",
    "AD9363",
    "AD9364",
    "LIBRESDR"
};

namespace {
    constexpr size_t RING_SLOTS = 8;
    constexpr size_t MAX_SWAP_SAMPLES = 262144;
    constexpr const char* MANUAL_DEV_KEY = "manual_uri";
    constexpr const char* MANUAL_DEV_LABEL = "Manual IP / URI";

    std::string normalizeManualUri(const char* raw) {
        if (!raw) { return ""; }
        std::string s(raw);
        size_t start = s.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) { return ""; }
        size_t end = s.find_last_not_of(" \t\r\n");
        s = s.substr(start, end - start + 1);

        const char* schemes[] = { "ip:", "usb:", "local:", "serial:" };
        for (const char* scheme : schemes) {
            size_t len = std::strlen(scheme);
            if (s.size() >= len) {
                bool match = true;
                for (size_t i = 0; i < len; ++i) {
                    if (std::tolower(static_cast<unsigned char>(s[i])) != scheme[i]) {
                        match = false;
                        break;
                    }
                }
                if (match) {
                    return std::string(scheme) + s.substr(len);
                }
            }
        }
        return "ip:" + s;
    }

    struct BufferPlan {
        size_t samples;
        unsigned int kernelBuffers;
    };

    BufferPlan selectBufferPlan(int sampleRate, int manualSamples) {
        if (manualSamples > 0) {
            unsigned int kbufs = (manualSamples >= 2097152) ? 4u
                               : (sampleRate >= 10000000 || manualSamples >= 262144) ? 8u
                               : (sampleRate >= 5000000 || manualSamples >= 131072) ? 6u : 4u;
            return { static_cast<size_t>(manualSamples), kbufs };
        }
        if (sampleRate < 5000000) { return { 32768, 4 }; }
        if (sampleRate < 10000000) { return { 131072, 6 }; }
        if (sampleRate < 20000000) { return { 262144, 8 }; }
        if (sampleRate < 26000000) { return { 524288, 8 }; }
        return { 1048576, 8 };
    }

    std::string formatBufferLabel(size_t samples) {
        if (samples >= 1048576 && (samples % 1048576) == 0) {
            return std::to_string(samples / 1048576) + "M";
        }
        if (samples >= 1024 && (samples % 1024) == 0) {
            return std::to_string(samples / 1024) + "K";
        }
        return std::to_string(samples);
    }
}

class PlutoSDRSourceModule : public ModuleManager::Instance {
public:
    PlutoSDRSourceModule(std::string name) {
        this->name = name;

        // Define valid samplerates
        for (int sr = 1000000; sr <= 61440000; sr += 500000) {
            samplerates.define(sr, getBandwdithScaled(sr), sr);
        }
        samplerates.define(61440000, getBandwdithScaled(61440000.0), 61440000.0);

        // Define valid bandwidths
        bandwidths.define(0, "Auto", 0);
        for (int bw = 1000000.0; bw <= 52000000; bw += 500000) {
            bandwidths.define(bw, getBandwdithScaled(bw), bw);
        }

        // Define gain modes
        gainModes.define("manual", "Manual", "manual");
        gainModes.define("fast_attack", "Fast Attack", "fast_attack");
        gainModes.define("slow_attack", "Slow Attack", "slow_attack");
        gainModes.define("hybrid", "Hybrid", "hybrid");

        // Define RX buffer size overrides (0 = sample-rate tiered Auto)
        bufferSizes.define(0, "Auto", 0);
        bufferSizes.define(32768, "32K", 32768);
        bufferSizes.define(65536, "64K", 65536);
        bufferSizes.define(131072, "128K", 131072);
        bufferSizes.define(262144, "256K", 262144);
        bufferSizes.define(524288, "512K", 524288);
        bufferSizes.define(1048576, "1M", 1048576);
        bufferSizes.define(2097152, "2M", 2097152);

        // Load device & manual URI before refreshing so the manual entry gets the saved value
        config.acquire();
        if (config.conf.contains("manualUri") && config.conf["manualUri"].is_string()) {
            std::string savedManual = config.conf["manualUri"];
            snprintf(manualUriBuf, sizeof(manualUriBuf), "%s", savedManual.c_str());
        }
        devDesc = config.conf["device"];
        config.release();

        // Enumerate devices
        refresh();

        // Select device
        select(devDesc);

        // Register source
        handler.ctx = this;
        handler.selectHandler = menuSelected;
        handler.deselectHandler = menuDeselected;
        handler.menuHandler = menuHandler;
        handler.startHandler = start;
        handler.stopHandler = stop;
        handler.tuneHandler = tune;
        handler.stream = &stream;
        sigpath::sourceManager.registerSource("PlutoSDR", &handler);
    }

    ~PlutoSDRSourceModule() {
        stop(this);
        sigpath::sourceManager.unregisterSource("PlutoSDR");
    }

    void postInit() {}

    void enable() {
        enabled = true;
    }

    void disable() {
        enabled = true;
    }

    bool isEnabled() {
        return enabled;
    }

private:
    std::string getBandwdithScaled(double bw) {
        char buf[1024];
        if (bw >= 1000000.0) {
            sprintf(buf, "%.1lfMHz", bw / 1000000.0);
        }
        else if (bw >= 1000.0) {
            sprintf(buf, "%.1lfKHz", bw / 1000.0);
        }
        else {
            sprintf(buf, "%.1lfHz", bw);
        }
        return std::string(buf);
    }

    void refresh() {
        // Clear device list
        devices.clear();

        // Create scan context
        iio_scan_context* sctx = iio_create_scan_context(NULL, 0);
        if (!sctx) {
            flog::error("Failed get scan context");
        }
        else {
            // Create parsing regexes
            std::regex backendRgx(".+(?=:)", std::regex::ECMAScript);
            std::regex modelRgx("\\(.+(?=\\),)", std::regex::ECMAScript);
            std::regex serialRgx("serial=[^ ]+", std::regex::ECMAScript);

            // Enumerate devices
            iio_context_info** ctxInfoList = NULL;
            ssize_t count = iio_scan_context_get_info_list(sctx, &ctxInfoList);
            if (count < 0) {
                flog::error("Failed to enumerate contexts");
            }
            else {
                for (ssize_t i = 0; i < count; i++) {
                    iio_context_info* info = ctxInfoList[i];
                    std::string desc = iio_context_info_get_description(info);
                    std::string duri = iio_context_info_get_uri(info);

                    // Compute an upper case version of the desc for device detection
                    std::string upperDesc;
                    upperDesc.reserve(desc.size());
                    for (char c : desc) { upperDesc += std::toupper(c); }

                    // If the device is not a plutosdr, don't include it
                    bool isPluto = false;
                    for (const auto type : deviceWhiteList) {
                        if (upperDesc.find(type) != std::string::npos) {
                            isPluto = true;
                            break;
                        }
                    }
                    if (!isPluto) {
                        flog::warn("Ignored IIO device: [{}] {}", duri, desc);
                        continue;
                    }

                    // Extract the backend
                    std::string backend = "unknown";
                    std::smatch backendMatch;
                    if (std::regex_search(duri, backendMatch, backendRgx)) {
                        backend = backendMatch[0];
                    }

                    // Extract the model
                    std::string model = "Unknown";
                    std::smatch modelMatch;
                    if (std::regex_search(desc, modelMatch, modelRgx)) {
                        model = modelMatch[0];
                        int parenthPos = model.find('(');
                        if (parenthPos != std::string::npos) {
                            model = model.substr(parenthPos+1);
                        }
                    }

                    // Extract the serial
                    std::string serial = "unknown";
                    std::smatch serialMatch;
                    if (std::regex_search(desc, serialMatch, serialRgx)) {
                        serial = serialMatch[0].str().substr(7);
                    }

                    // Construct the device name
                    std::string devName = '(' + backend + ") " + model + " [" + serial + ']';

                    // Skip duplicate devices
                    if (devices.keyExists(desc) || devices.nameExists(devName) || devices.valueExists(duri)) { continue; }

                    // Save device
                    devices.define(desc, devName, duri);
                }
                iio_context_info_list_free(ctxInfoList);
            }

            // Destroy scan context
            iio_scan_context_destroy(sctx);
        }

        // Always expose a manual IP / URI entry (especially for Android where mDNS/DNS-SD is unavailable)
        devices.define(MANUAL_DEV_KEY, MANUAL_DEV_LABEL, normalizeManualUri(manualUriBuf));
    }

    void select(const std::string& desc) {
        // If no device is available, give up
        if (devices.empty()) {
            devDesc.clear();
            return;
        }

        // If the device is not available, select the first one
        if (!devices.keyExists(desc)) {
            select(devices.key(0));
            return;
        }

        // Update URI
        devDesc = desc;
        devId = devices.keyId(desc);
        uri = (devDesc == MANUAL_DEV_KEY) ? normalizeManualUri(manualUriBuf) : devices.value(devId);

        // TODO: Enumerate capabilities

        // Load defaults
        samplerate = 4000000;
        bandwidth = 0;
        bufferSize = 0;
        gmId = 0;
        gain = -1.0f;

        // Load device config
        config.acquire();
        if (config.conf["devices"][devDesc].contains("samplerate")) {
            samplerate = config.conf["devices"][devDesc]["samplerate"];
        }
        if (config.conf["devices"][devDesc].contains("bandwidth")) {
            bandwidth = config.conf["devices"][devDesc]["bandwidth"];
        }
        if (config.conf["devices"][devDesc].contains("bufferSize")) {
            bufferSize = config.conf["devices"][devDesc]["bufferSize"];
        }
        if (config.conf["devices"][devDesc].contains("gainMode")) {
            // Select given gain mode or default if invalid
            std::string gm = config.conf["devices"][devDesc]["gainMode"];
            if (gainModes.keyExists(gm)) {
                gmId = gainModes.keyId(gm);
            }
            else {
                gmId = 0;
            }
        }
        if (config.conf["devices"][devDesc].contains("gain")) {
            gain = config.conf["devices"][devDesc]["gain"];
            gain = std::clamp<int>(gain, -1.0f, 73.0f);
        }
        config.release();

        // Update samplerate ID
        if (samplerates.keyExists(samplerate)) {
            srId = samplerates.keyId(samplerate);
        }
        else {
            srId = 0;
            samplerate = samplerates.value(srId);
        }

        // Update bandwidth ID
        if (bandwidths.keyExists(bandwidth)) {
            bwId = bandwidths.keyId(bandwidth);
        }
        else {
            bwId = 0;
            bandwidth = bandwidths.value(bwId);
        }

        // Update buffer size ID
        if (bufferSizes.keyExists(bufferSize)) {
            bsId = bufferSizes.keyId(bufferSize);
        }
        else {
            bsId = 0;
            bufferSize = 0;
        }
    }

    static void menuSelected(void* ctx) {
        PlutoSDRSourceModule* _this = (PlutoSDRSourceModule*)ctx;
        core::setInputSampleRate(_this->samplerate);
        flog::info("PlutoSDRSourceModule '{0}': Menu Select!", _this->name);
    }

    static void menuDeselected(void* ctx) {
        PlutoSDRSourceModule* _this = (PlutoSDRSourceModule*)ctx;
        flog::info("PlutoSDRSourceModule '{0}': Menu Deselect!", _this->name);
    }

    static void start(void* ctx) {
        PlutoSDRSourceModule* _this = (PlutoSDRSourceModule*)ctx;
        if (_this->running) { return; }

        // If no device is selected, give up
        if (_this->devDesc == MANUAL_DEV_KEY) {
            _this->uri = normalizeManualUri(_this->manualUriBuf);
        }
        if (_this->devDesc.empty() || _this->uri.empty()) {
            flog::error("PlutoSDR: no valid device URI selected");
            return;
        }

        // Open context
        _this->ctx = iio_create_context_from_uri(_this->uri.c_str());
        if (_this->ctx == NULL) {
            flog::error("Could not open pluto ({})", _this->uri);
            return;
        }

        // Get phy and device handle
        _this->phy = iio_context_find_device(_this->ctx, "ad9361-phy");
        if (_this->phy == NULL) {
            flog::error("Could not connect to pluto phy");
            iio_context_destroy(_this->ctx);
            return;
        }
        _this->dev = iio_context_find_device(_this->ctx, "cf-ad9361-lpc");
        if (_this->dev == NULL) {
            flog::error("Could not connect to pluto dev");
            iio_context_destroy(_this->ctx);
            return;
        }

        // Get RX channels
        _this->rxChan = iio_device_find_channel(_this->phy, "voltage0", false);
        _this->rxLO = iio_device_find_channel(_this->phy, "altvoltage0", true);

        // Enable RX LO and disable TX
        iio_channel_attr_write_bool(iio_device_find_channel(_this->phy, "altvoltage1", true), "powerdown", true);
        iio_channel_attr_write_bool(_this->rxLO, "powerdown", false);

        // Configure RX channel
        iio_channel_attr_write(_this->rxChan, "rf_port_select", "A_BALANCED");
        iio_channel_attr_write_longlong(_this->rxLO, "frequency", round(_this->freq));                              // Freq
        iio_channel_attr_write_bool(_this->rxChan, "filter_fir_en", true);                                          // Digital filter
        iio_channel_attr_write_longlong(_this->rxChan, "sampling_frequency", round(_this->samplerate));             // Sample rate
        iio_channel_attr_write(_this->rxChan, "gain_control_mode", _this->gainModes.value(_this->gmId).c_str());    // Gain mode
        iio_channel_attr_write_double(_this->rxChan, "hardwaregain", _this->gain);                                  // Gain
        _this->setBandwidth(_this->bandwidth);
        
        // Configure the ADC filters
        ad9361_set_bb_rate(_this->phy, round(_this->samplerate));

        BufferPlan plan = selectBufferPlan(_this->samplerate, _this->bufferSize);
        unsigned int timeoutMs = std::max<unsigned int>(5000u,
            static_cast<unsigned int>((plan.samples * 3000.0) / std::max(1, _this->samplerate) + 2000.0));
        iio_context_set_timeout(_this->ctx, timeoutMs);

        // Acquire and enable RX channels before creating the buffer
        _this->rx0_i = iio_device_find_channel(_this->dev, "voltage0", 0);
        _this->rx0_q = iio_device_find_channel(_this->dev, "voltage1", 0);
        if (!_this->rx0_i || !_this->rx0_q) {
            flog::error("Failed to acquire RX channels");
            iio_context_destroy(_this->ctx);
            _this->ctx = NULL;
            return;
        }
        iio_channel_enable(_this->rx0_i);
        iio_channel_enable(_this->rx0_q);

        _this->ringSlots.assign(RING_SLOTS, std::vector<int16_t>(plan.samples * 2));
        _this->ringSlotSamples.assign(RING_SLOTS, 0);
        _this->ringHead = 0;
        _this->ringTail = 0;
        _this->ringCount = 0;
        _this->ringStop = false;
        _this->hostDrops = 0;
        _this->measuredSampleRate.store(0.0, std::memory_order_relaxed);

        _this->rxbuf = _this->createRxBuffer(plan, &_this->activeBufSamples, &_this->activeKernelBuffers);
        if (!_this->rxbuf) {
            flog::error("Could not create RX buffer");
            _this->ringSlots.clear();
            _this->ringSlotSamples.clear();
            iio_channel_disable(_this->rx0_i);
            iio_channel_disable(_this->rx0_q);
            _this->rx0_i = NULL;
            _this->rx0_q = NULL;
            iio_context_destroy(_this->ctx);
            _this->ctx = NULL;
            return;
        }

        if (_this->activeBufSamples != plan.samples) {
            for (auto& slot : _this->ringSlots) {
                slot.resize(_this->activeBufSamples * 2);
            }
        }

        // Start decoupled I/O and DSP conversion threads
        _this->running = true;
        _this->ioThread = std::thread(ioWorker, _this);
        _this->dspThread = std::thread(dspWorker, _this);
        flog::info("PlutoSDRSourceModule '{0}': Start (buffer {1} samples x {2} kernel buffers)!",
                   _this->name, static_cast<uint64_t>(_this->activeBufSamples), static_cast<uint32_t>(_this->activeKernelBuffers));
    }

    static void stop(void* ctx) {
        PlutoSDRSourceModule* _this = (PlutoSDRSourceModule*)ctx;
        if (!_this->running) { return; }

        // Cancel blocking refill, wake DSP worker, and stop downstream stream
        _this->running = false;
        if (_this->rxbuf != NULL) {
            iio_buffer_cancel(_this->rxbuf);
        }
        {
            std::lock_guard<std::mutex> lck(_this->ringMtx);
            _this->ringStop = true;
        }
        _this->ringCV.notify_all();
        _this->stream.stopWriter();
        if (_this->ioThread.joinable()) { _this->ioThread.join(); }
        if (_this->dspThread.joinable()) { _this->dspThread.join(); }
        _this->stream.clearWriteStop();

        if (_this->rxbuf != NULL) {
            iio_buffer_destroy(_this->rxbuf);
            _this->rxbuf = NULL;
        }
        if (_this->rx0_i != NULL) {
            iio_channel_disable(_this->rx0_i);
            _this->rx0_i = NULL;
        }
        if (_this->rx0_q != NULL) {
            iio_channel_disable(_this->rx0_q);
            _this->rx0_q = NULL;
        }
        if (_this->ctx != NULL) {
            iio_context_destroy(_this->ctx);
            _this->ctx = NULL;
        }
        _this->phy = NULL;
        _this->dev = NULL;
        _this->rxLO = NULL;
        _this->rxChan = NULL;
        _this->ringSlots.clear();
        _this->ringSlotSamples.clear();

        flog::info("PlutoSDRSourceModule '{0}': Stop!", _this->name);
    }

    static void tune(double freq, void* ctx) {
        PlutoSDRSourceModule* _this = (PlutoSDRSourceModule*)ctx;
        _this->freq = freq;
        if (_this->running) {
            // Tune device
            iio_channel_attr_write_longlong(_this->rxLO, "frequency", round(freq));
        }
        flog::info("PlutoSDRSourceModule '{0}': Tune: {1}!", _this->name, freq);
    }

    static void menuHandler(void* ctx) {
        PlutoSDRSourceModule* _this = (PlutoSDRSourceModule*)ctx;

        if (_this->running) { SmGui::BeginDisabled(); }
        SmGui::FillWidth();
        SmGui::ForceSync();
        if (SmGui::Combo("##plutosdr_dev_sel", &_this->devId, _this->devices.txt)) {
            _this->select(_this->devices.key(_this->devId));
            core::setInputSampleRate(_this->samplerate);
            config.acquire();
            config.conf["device"] = _this->devices.key(_this->devId);
            config.release(true);
        }

        if (_this->devDesc == MANUAL_DEV_KEY) {
            SmGui::LeftLabel("IP / URI");
            SmGui::FillWidth();
            if (SmGui::InputText(CONCAT("##_pluto_uri_", _this->name), _this->manualUriBuf, sizeof(_this->manualUriBuf))) {
                _this->uri = normalizeManualUri(_this->manualUriBuf);
                config.acquire();
                config.conf["manualUri"] = std::string(_this->manualUriBuf);
                config.release(true);
            }
        }

        if (SmGui::Combo(CONCAT("##_pluto_sr_", _this->name), &_this->srId, _this->samplerates.txt)) {
            _this->samplerate = _this->samplerates.value(_this->srId);
            core::setInputSampleRate(_this->samplerate);
            if (!_this->devDesc.empty()) {
                config.acquire();
                config.conf["devices"][_this->devDesc]["samplerate"] = _this->samplerate;
                config.release(true);
            }
        }

        // Refresh button
        SmGui::SameLine();
        SmGui::FillWidth();
        SmGui::ForceSync();
        if (SmGui::Button(CONCAT("Refresh##_pluto_refr_", _this->name))) {
            _this->refresh();
            _this->select(_this->devDesc);
            core::setInputSampleRate(_this->samplerate);
        }

        SmGui::LeftLabel("Buffer Size");
        SmGui::FillWidth();
        if (SmGui::Combo(CONCAT("##_pluto_buf_", _this->name), &_this->bsId, _this->bufferSizes.txt)) {
            _this->bufferSize = _this->bufferSizes.value(_this->bsId);
            if (!_this->devDesc.empty()) {
                config.acquire();
                config.conf["devices"][_this->devDesc]["bufferSize"] = _this->bufferSize;
                config.release(true);
            }
        }
        if (_this->running) { SmGui::EndDisabled(); }

        SmGui::LeftLabel("Bandwidth");
        SmGui::FillWidth();
        if (SmGui::Combo(CONCAT("##_pluto_bw_", _this->name), &_this->bwId, _this->bandwidths.txt)) {
            _this->bandwidth = _this->bandwidths.value(_this->bwId);
            if (_this->running) {
                _this->setBandwidth(_this->bandwidth);
            }
            if (!_this->devDesc.empty()) {
                config.acquire();
                config.conf["devices"][_this->devDesc]["bandwidth"] = _this->bandwidth;
                config.release(true);
            }
        }

        SmGui::LeftLabel("Gain Mode");
        SmGui::FillWidth();
        SmGui::ForceSync();
        if (SmGui::Combo(CONCAT("##_pluto_gainmode_select_", _this->name), &_this->gmId, _this->gainModes.txt)) {
            if (_this->running) {
                iio_channel_attr_write(_this->rxChan, "gain_control_mode", _this->gainModes.value(_this->gmId).c_str());
            }
            if (!_this->devDesc.empty()) {
                config.acquire();
                config.conf["devices"][_this->devDesc]["gainMode"] = _this->gainModes.key(_this->gmId);
                config.release(true);
            }
        }

        SmGui::LeftLabel("Gain");
        if (_this->gmId) { SmGui::BeginDisabled(); }
        SmGui::FillWidth();
        if (SmGui::SliderFloatWithSteps(CONCAT("##_pluto_gain__", _this->name), &_this->gain, -1.0f, 73.0f, 1.0f, SmGui::FMT_STR_FLOAT_DB_NO_DECIMAL)) {
            if (_this->running) {
                iio_channel_attr_write_double(_this->rxChan, "hardwaregain", _this->gain);
            }
            if (!_this->devDesc.empty()) {
                config.acquire();
                config.conf["devices"][_this->devDesc]["gain"] = _this->gain;
                config.release(true);
            }
        }
        if (_this->gmId) { SmGui::EndDisabled(); }

        if (_this->running) {
            char buf[128];
            double actualSr = _this->measuredSampleRate.load(std::memory_order_relaxed);
            uint64_t drops = _this->hostDrops.load(std::memory_order_relaxed);
            if (actualSr > 0.0) {
                snprintf(buf, sizeof(buf), "Buffer: %s x %u | %.2f MSPS (drops: %llu)",
                         formatBufferLabel(_this->activeBufSamples).c_str(),
                         _this->activeKernelBuffers,
                         actualSr / 1e6,
                         static_cast<unsigned long long>(drops));
            }
            else {
                snprintf(buf, sizeof(buf), "Buffer: %s x %u (drops: %llu)",
                         formatBufferLabel(_this->activeBufSamples).c_str(),
                         _this->activeKernelBuffers,
                         static_cast<unsigned long long>(drops));
            }
            if (actualSr > 0.0 && actualSr < _this->samplerate * 0.99) {
                SmGui::TextColored(ImVec4(1.0f, 0.6f, 0.0f, 1.0f), buf);
            }
            else {
                SmGui::Text(buf);
            }
        }
    }

    void setBandwidth(int bw) {
        if (bw > 0) {
            iio_channel_attr_write_longlong(rxChan, "rf_bandwidth", bw);
        }
        else {
            iio_channel_attr_write_longlong(rxChan, "rf_bandwidth", std::min<int>(samplerate, 52000000));
        }
    }

    iio_buffer* createRxBuffer(const BufferPlan& plan, size_t* outSamples, unsigned int* outKernelBuffers) {
        const unsigned int kCandidates[] = { 8u, 6u, 4u };
        size_t s = plan.samples;
        while (s >= 32768) {
            unsigned int maxK = (s >= 2097152) ? 4u : (s == plan.samples ? plan.kernelBuffers : 8u);
            for (unsigned int k : kCandidates) {
                if (k > maxK) { continue; }
                iio_device_set_kernel_buffers_count(dev, k);
                iio_buffer* buf = iio_device_create_buffer(dev, s, false);
                if (buf) {
                    if (s != plan.samples || k != plan.kernelBuffers) {
                        flog::warn("PlutoSDR: negotiated RX buffer {} x {} (requested {} x {})",
                                   static_cast<uint64_t>(s), static_cast<uint32_t>(k),
                                   static_cast<uint64_t>(plan.samples), static_cast<uint32_t>(plan.kernelBuffers));
                    }
                    *outSamples = s;
                    *outKernelBuffers = k;
                    return buf;
                }
            }
            s /= 2;
        }
        size_t legacy = std::max<size_t>(4096, static_cast<size_t>(samplerate / 200.0f));
        iio_device_set_kernel_buffers_count(dev, 4);
        iio_buffer* buf = iio_device_create_buffer(dev, legacy, false);
        if (buf) {
            *outSamples = legacy;
            *outKernelBuffers = 4;
        }
        return buf;
    }

    static void ioWorker(void* ctx) {
        PlutoSDRSourceModule* _this = (PlutoSDRSourceModule*)ctx;
        auto rateWinStart = std::chrono::steady_clock::now();
        uint64_t rateSamples = 0;
        while (_this->running) {
            ssize_t nbytes = iio_buffer_refill(_this->rxbuf);
            if (!_this->running || nbytes <= 0) { break; }

            const int16_t* buf = static_cast<const int16_t*>(iio_buffer_first(_this->rxbuf, _this->rx0_i));
            if (!buf) { break; }

            size_t samples = std::min(_this->activeBufSamples, static_cast<size_t>(nbytes) / (2 * sizeof(int16_t)));
            if (!samples) { continue; }

            rateSamples += samples;
            auto now = std::chrono::steady_clock::now();
            double elapsed = std::chrono::duration<double>(now - rateWinStart).count();
            if (elapsed >= 0.5) {
                _this->measuredSampleRate.store(static_cast<double>(rateSamples) / elapsed, std::memory_order_relaxed);
                rateWinStart = now;
                rateSamples = 0;
            }

            std::lock_guard<std::mutex> lck(_this->ringMtx);
            if (_this->ringCount >= RING_SLOTS) {
                _this->hostDrops.fetch_add(1, std::memory_order_relaxed);
                continue;
            }
            std::memcpy(_this->ringSlots[_this->ringTail].data(), buf, samples * 2 * sizeof(int16_t));
            _this->ringSlotSamples[_this->ringTail] = samples;
            _this->ringTail = (_this->ringTail + 1) % RING_SLOTS;
            ++_this->ringCount;
            _this->ringCV.notify_one();
        }
        {
            std::lock_guard<std::mutex> lck(_this->ringMtx);
            _this->ringStop = true;
        }
        _this->ringCV.notify_all();
    }

    static void dspWorker(void* ctx) {
        PlutoSDRSourceModule* _this = (PlutoSDRSourceModule*)ctx;
        std::vector<int16_t> localBuf(_this->activeBufSamples * 2);
        const double refillMs = (_this->activeBufSamples * 1000.0) / std::max(1, _this->samplerate);
        size_t prebufSlots = 1;
        if (refillMs > 12.0) {
            const size_t chunksPerRefill = std::max<size_t>(1, (_this->activeBufSamples + MAX_SWAP_SAMPLES - 1) / MAX_SWAP_SAMPLES);
            const size_t maxSafeSlots = std::max<size_t>(1, std::min<size_t>(RING_SLOTS / 2, 16 / chunksPerRefill));
            const size_t desiredSlots = static_cast<size_t>(std::ceil(120.0 / refillMs));
            prebufSlots = std::clamp<size_t>(desiredSlots, std::min<size_t>(2, maxSafeSlots), maxSafeSlots);
        }
        bool primed = (prebufSlots <= 1);
        while (true) {
            size_t samples = 0;
            {
                std::unique_lock<std::mutex> lck(_this->ringMtx);
                if (!primed) {
                    _this->ringCV.wait(lck, [_this, prebufSlots] {
                        return _this->ringCount >= prebufSlots || _this->ringStop || !_this->running;
                    });
                    if (_this->ringStop || !_this->running) { break; }
                    primed = true;
                }
                else {
                    _this->ringCV.wait(lck, [_this] { return _this->ringCount > 0 || _this->ringStop || !_this->running; });
                }
                if (_this->ringCount == 0 && (_this->ringStop || !_this->running)) { break; }
                localBuf.swap(_this->ringSlots[_this->ringHead]);
                samples = _this->ringSlotSamples[_this->ringHead];
                _this->ringHead = (_this->ringHead + 1) % RING_SLOTS;
                --_this->ringCount;
            }
            size_t offset = 0;
            while (offset < samples && _this->running) {
                int chunk = static_cast<int>(std::min<size_t>(samples - offset, MAX_SWAP_SAMPLES));
                volk_16i_s32f_convert_32f((float*)_this->stream.writeBuf, localBuf.data() + offset * 2, 32768.0f, chunk * 2);
                if (!_this->stream.swap(chunk)) { return; }
                offset += chunk;
            }
        }
    }

    std::string name;
    bool enabled = true;
    dsp::stream<dsp::complex_t> stream;
    SourceManager::SourceHandler handler;
    std::thread ioThread;
    std::thread dspThread;
    iio_context* ctx = NULL;
    iio_device* phy = NULL;
    iio_device* dev = NULL;
    iio_channel* rxLO = NULL;
    iio_channel* rxChan = NULL;
    iio_channel* rx0_i = NULL;
    iio_channel* rx0_q = NULL;
    iio_buffer* rxbuf = NULL;
    std::atomic<bool> running = false;

    std::mutex ringMtx;
    std::condition_variable ringCV;
    std::vector<std::vector<int16_t>> ringSlots;
    std::vector<size_t> ringSlotSamples;
    size_t ringHead = 0;
    size_t ringTail = 0;
    size_t ringCount = 0;
    bool ringStop = false;
    size_t activeBufSamples = 0;
    unsigned int activeKernelBuffers = 0;
    std::atomic<uint64_t> hostDrops = 0;
    std::atomic<double> measuredSampleRate = 0.0;

    std::string devDesc = "";
    std::string uri = "";
    char manualUriBuf[256] = "192.168.2.1";

    double freq;
    int samplerate = 4000000;
    int bandwidth = 0;
    int bufferSize = 0;
    float gain = -1;

    int devId = 0;
    int srId = 0;
    int bwId = 0;
    int bsId = 0;
    int gmId = 0;

    OptionList<std::string, std::string> devices;
    OptionList<int, double> samplerates;
    OptionList<int, double> bandwidths;
    OptionList<int, int> bufferSizes;
    OptionList<std::string, std::string> gainModes;
};

MOD_EXPORT void _INIT_() {
    json defConf = {};
    defConf["device"] = "";
    defConf["manualUri"] = "192.168.2.1";
    defConf["devices"] = {};
    config.setPath(core::args["root"].s() + "/plutosdr_source_config.json");
    config.load(defConf);
    config.enableAutoSave();

    // Reset the configuration if the old format is still used
    config.acquire();
    if (!config.conf.contains("device") || !config.conf.contains("devices")) {
        config.conf = defConf;
        config.release(true);
    }
    else {
        config.release();
    }
}

MOD_EXPORT ModuleManager::Instance* _CREATE_INSTANCE_(std::string name) {
    return new PlutoSDRSourceModule(name);
}

MOD_EXPORT void _DELETE_INSTANCE_(ModuleManager::Instance* instance) {
    delete (PlutoSDRSourceModule*)instance;
}

MOD_EXPORT void _END_() {
    config.disableAutoSave();
    config.save();
}
