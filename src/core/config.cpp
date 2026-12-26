#include "core/config.h"

#include "core/logger.h"

#include <algorithm>
#include <fstream>

namespace ua
{

namespace
{

nlohmann::json crosshairSettingsJson(const CrosshairSettings& c)
{
    return nlohmann::json{
        {"style", c.style},
        {"length", c.length},
        {"gap", c.gap},
        {"thickness", c.thickness},
        {"centerDot", c.centerDot},
        {"dotSize", c.dotSize},
        {"color", c.color},
        {"opacity", c.opacity},
        {"outline", c.outline},
        {"outlineThickness", c.outlineThickness},
        {"outlineColor", c.outlineColor},
        {"outlineOpacity", c.outlineOpacity},
        {"circleRadius", c.circleRadius},
        {"rotation", c.rotation},
        {"offsetX", c.offsetX},
        {"offsetY", c.offsetY},
        {"independentArms", c.independentArms},
        {"topLength", c.topLength},
        {"bottomLength", c.bottomLength},
        {"leftLength", c.leftLength},
        {"rightLength", c.rightLength},
        {"separateDotColor", c.separateDotColor},
        {"dotColor", c.dotColor},
    };
}

nlohmann::json crosshairCustomJson(const std::vector<Settings::NamedCrosshair>& customs)
{
    nlohmann::json arr = nlohmann::json::array();
    for (size_t i = 0; i < customs.size() && i < 5; ++i)
        arr.push_back({ {"name", customs[i].name},
                        {"settings", crosshairSettingsJson(customs[i].settings)} });
    return arr;
}

void readCrosshairSettings(const nlohmann::json& x, CrosshairSettings& c)
{
    if (x.contains("style")) c.style = x["style"].get<int>();
    // Numeric fields read as float first: early configs may hold floats.
    if (x.contains("length")) c.length = static_cast<int>(x["length"].get<float>());
    if (x.contains("gap")) c.gap = static_cast<int>(x["gap"].get<float>());
    if (x.contains("thickness")) c.thickness = static_cast<int>(x["thickness"].get<float>());
    if (x.contains("centerDot")) c.centerDot = x["centerDot"].get<bool>();
    if (x.contains("dotSize")) c.dotSize = static_cast<int>(x["dotSize"].get<float>());
    if (x.contains("color")) c.color = x["color"].get<uint32_t>();
    if (x.contains("opacity")) c.opacity = x["opacity"].get<float>();
    if (x.contains("outline")) c.outline = x["outline"].get<bool>();
    if (x.contains("outlineThickness")) c.outlineThickness = static_cast<int>(x["outlineThickness"].get<float>());
    if (x.contains("outlineColor")) c.outlineColor = x["outlineColor"].get<uint32_t>();
    if (x.contains("outlineOpacity")) c.outlineOpacity = x["outlineOpacity"].get<float>();
    if (x.contains("circleRadius")) c.circleRadius = static_cast<int>(x["circleRadius"].get<float>());
    if (x.contains("rotation")) c.rotation = x["rotation"].get<float>();
    if (x.contains("offsetX")) c.offsetX = static_cast<int>(x["offsetX"].get<float>());
    if (x.contains("offsetY")) c.offsetY = static_cast<int>(x["offsetY"].get<float>());
    if (x.contains("independentArms")) c.independentArms = x["independentArms"].get<bool>();
    if (x.contains("topLength")) c.topLength = static_cast<int>(x["topLength"].get<float>());
    if (x.contains("bottomLength")) c.bottomLength = static_cast<int>(x["bottomLength"].get<float>());
    if (x.contains("leftLength")) c.leftLength = static_cast<int>(x["leftLength"].get<float>());
    if (x.contains("rightLength")) c.rightLength = static_cast<int>(x["rightLength"].get<float>());
    if (x.contains("separateDotColor")) c.separateDotColor = x["separateDotColor"].get<bool>();
    if (x.contains("dotColor")) c.dotColor = x["dotColor"].get<uint32_t>();
    sanitizeCrosshair(c);
}

} // namespace

nlohmann::json Settings::toJson() const
{
    return nlohmann::json{
        {"version", 9},
        {"capture", {
            {"method", captureMethod},
            {"screenWidth", screenWidth},
            {"screenHeight", screenHeight},
            {"captureWidth", captureWidth},
            {"captureHeight", captureHeight},
            {"autoGameDetection", autoGameDetection},
            {"monitorIndex", monitorIndex},
            {"targetWindowClass", targetWindowClass},
            {"dllHookingOptimizations", dllHookingOptimizations},
        }},
        {"aim", {
            {"trackingEnabled", trackingEnabled},            {"holdToActivate", holdToActivate},
            {"holdKey", holdKey},
            {"holdVirtualKey", holdVirtualKey},
            {"fovSize", fovSize},
            {"trackingSpeed", trackingSpeed},
            {"trackingDamp", trackingDamp},
            {"confidenceThreshold", confidenceThreshold},
            {"aimPoint", aimPoint},
            {"aimZone", aimZone},
            {"aimOffsetX", aimOffsetX},
            {"aimOffsetY", aimOffsetY},
            {"smoothing", smoothing},
            {"deadzone", deadzone},
            {"maxPixelsPerTick", maxPixelsPerTick},
            {"mouseSensitivityPercent", mouseSensitivityPercent},
            {"inputMethod", inputMethod},
            {"piHost", piHost},
            {"piPort", piPort},
            {"gamepadStickScale", gamepadStickScale},
            {"gamepadInvertY", gamepadInvertY},
            {"triggerEnabled", triggerEnabled},
            {"triggerDelayMs", triggerDelayMs},
        }},
        {"detection", {
            {"enhancedLowFov", enhancedLowFov},
            {"showContextWindowFov", showContextWindowFov},
            {"debugDetectionLogging", debugDetectionLogging},
        }},
        {"visuals", {
            {"showScreenCapture", showScreenCapture},
            {"showDebugOverlay", showDebugOverlay},
            {"showTracerLines", showTracerLines},
            {"showTargetBoxes", showTargetBoxes},
            {"showFovRing", showFovRing},
            {"overlayOpacity", overlayOpacity},
            {"showHeadDot", showHeadDot},
            {"streamProof", streamProof},
            {"uiTheme", uiTheme},
            {"uiSounds", uiSounds},
            {"colorFovRing", colorFovRing},
            {"colorBoxes", colorBoxes},
            {"colorLockedBox", colorLockedBox},
            {"colorTracer", colorTracer},
            {"colorHeadDot", colorHeadDot},
            {"colorContextRing", colorContextRing},
        }},
        {"crosshair", {
            {"enabled", crosshair.enabled},
            {"activeProfile", crosshairProfile},
            {"current", crosshairSettingsJson(crosshair)},
            {"customProfiles", crosshairCustomJson(crosshairCustom)},
        }},
        {"performance", {
            {"vsync", vsync},
            {"maxFpsEnabled", maxFpsEnabled},
            {"fpsCap", fpsCap},
            {"showLatency", showLatency},
            {"fastPreprocess", fastPreprocess},
        }},
        {"inference", {
            {"backend", backend},
            {"modelPath", modelPath},
            {"enginePath", enginePath},
            {"inputWidth", inputWidth},
            {"inputHeight", inputHeight},
            {"iouThreshold", iouThreshold},
        }},
    };
}

void Settings::fromJson(const nlohmann::json& j)
{
    const int version = j.value("version", 1);
    // Legacy tick-crosshair migration staging (removed system, read once).
    bool legacyCrosshairOn = false;
    uint32_t legacyCrosshairColor = 0xFFFFFFFFu;
    bool hasLegacyCrosshairColor = false;
    if (j.contains("capture"))
    {
        const auto& c = j["capture"];
        if (c.contains("method")) captureMethod = c["method"].get<std::string>();
        if (c.contains("screenWidth")) screenWidth = c["screenWidth"].get<int>();
        if (c.contains("screenHeight")) screenHeight = c["screenHeight"].get<int>();
        if (c.contains("captureWidth")) captureWidth = c["captureWidth"].get<int>();
        if (c.contains("captureHeight")) captureHeight = c["captureHeight"].get<int>();
        if (c.contains("autoGameDetection")) autoGameDetection = c["autoGameDetection"].get<bool>();
        if (c.contains("monitorIndex")) monitorIndex = c["monitorIndex"].get<int>();
        if (c.contains("targetWindowClass")) targetWindowClass = c["targetWindowClass"].get<std::string>();
        if (c.contains("dllHookingOptimizations")) dllHookingOptimizations = c["dllHookingOptimizations"].get<bool>();
    }
    if (j.contains("aim"))
    {
        const auto& a = j["aim"];
        if (a.contains("trackingEnabled")) trackingEnabled = a["trackingEnabled"].get<bool>();
        if (a.contains("holdToActivate")) holdToActivate = a["holdToActivate"].get<bool>();
        if (a.contains("holdKey")) holdKey = a["holdKey"].get<std::string>();
        if (a.contains("holdVirtualKey")) holdVirtualKey = a["holdVirtualKey"].get<int>();
        if (a.contains("fovSize")) fovSize = a["fovSize"].get<int>();
        if (a.contains("trackingSpeed")) trackingSpeed = a["trackingSpeed"].get<int>();
        if (a.contains("trackingDamp")) trackingDamp = a["trackingDamp"].get<int>();
        if (a.contains("confidenceThreshold")) confidenceThreshold = a["confidenceThreshold"].get<int>();
        if (a.contains("aimPoint")) aimPoint = a["aimPoint"].get<int>();
        if (a.contains("aimZone")) aimZone = a["aimZone"].get<int>();
        if (a.contains("aimOffsetX")) aimOffsetX = a["aimOffsetX"].get<int>();
        if (a.contains("aimOffsetY")) aimOffsetY = a["aimOffsetY"].get<int>();
        else if (a.contains("aimOffset")) aimOffsetY = a["aimOffset"].get<int>();
        if (a.contains("smoothing")) smoothing = a["smoothing"].get<float>();
        if (a.contains("deadzone")) deadzone = a["deadzone"].get<float>();
        if (a.contains("maxPixelsPerTick")) maxPixelsPerTick = a["maxPixelsPerTick"].get<float>();
        if (a.contains("mouseSensitivityPercent")) mouseSensitivityPercent = a["mouseSensitivityPercent"].get<int>();
        if (a.contains("inputMethod"))
        {
            inputMethod = a["inputMethod"].get<std::string>();
            if (inputMethod == "fortnite" || inputMethod == "arduino")
                inputMethod = "pimouse"; // bypass eras: same intent, new transport
            if (inputMethod != "interception" && inputMethod != "gamepad" &&
                inputMethod != "pimouse" && inputMethod != "sendinput")
                inputMethod = "interception";
        }
        if (a.contains("piHost")) piHost = a["piHost"].get<std::string>();
        if (a.contains("piPort")) piPort = a["piPort"].get<int>();
        if (a.contains("gamepadStickScale")) gamepadStickScale = a["gamepadStickScale"].get<float>();
        if (a.contains("gamepadInvertY")) gamepadInvertY = a["gamepadInvertY"].get<bool>();
        if (a.contains("triggerEnabled")) triggerEnabled = a["triggerEnabled"].get<bool>();
        if (a.contains("triggerDelayMs")) triggerDelayMs = a["triggerDelayMs"].get<int>();
    }
    if (j.contains("detection"))
    {
        const auto& d = j["detection"];
        if (d.contains("enhancedLowFov")) enhancedLowFov = d["enhancedLowFov"].get<bool>();
        // Obsolete multiplier from the first iteration; old files may still
        // carry it. Ignored on purpose — never read, never written back.
        if (d.contains("showContextWindowFov")) showContextWindowFov = d["showContextWindowFov"].get<bool>();
        if (d.contains("debugDetectionLogging")) debugDetectionLogging = d["debugDetectionLogging"].get<bool>();
    }
    if (j.contains("visuals"))
    {
        const auto& v = j["visuals"];
        if (v.contains("showScreenCapture")) showScreenCapture = v["showScreenCapture"].get<bool>();
        if (v.contains("showDebugOverlay")) showDebugOverlay = v["showDebugOverlay"].get<bool>();
        if (v.contains("showTracerLines")) showTracerLines = v["showTracerLines"].get<bool>();
        if (v.contains("showTargetBoxes")) showTargetBoxes = v["showTargetBoxes"].get<bool>();
        if (v.contains("showFovRing")) showFovRing = v["showFovRing"].get<bool>();
        // Legacy tick crosshair (removed): migrate once into the custom
        // system when no new-format section exists. Never written back.
        if (v.contains("showCrosshair")) legacyCrosshairOn = v["showCrosshair"].get<bool>();
        if (v.contains("overlayOpacity")) overlayOpacity = v["overlayOpacity"].get<float>();
        if (v.contains("showHeadDot")) showHeadDot = v["showHeadDot"].get<bool>();
        if (v.contains("streamProof")) streamProof = v["streamProof"].get<bool>();
        if (v.contains("uiTheme")) uiTheme = v["uiTheme"].get<int>();
        if (v.contains("uiSounds")) uiSounds = v["uiSounds"].get<bool>();
        if (v.contains("colorFovRing")) colorFovRing = v["colorFovRing"].get<uint32_t>();
        if (v.contains("colorBoxes")) colorBoxes = v["colorBoxes"].get<uint32_t>();
        if (v.contains("colorLockedBox")) colorLockedBox = v["colorLockedBox"].get<uint32_t>();
        if (v.contains("colorTracer")) colorTracer = v["colorTracer"].get<uint32_t>();
        if (v.contains("colorCrosshair"))
        {
            legacyCrosshairColor = v["colorCrosshair"].get<uint32_t>();
            hasLegacyCrosshairColor = true;
        }
        if (v.contains("colorHeadDot")) colorHeadDot = v["colorHeadDot"].get<uint32_t>();
        if (v.contains("colorContextRing")) colorContextRing = v["colorContextRing"].get<uint32_t>();
    }
    if (j.contains("crosshair"))
    {
        const auto& x = j["crosshair"];
        if (x.contains("enabled")) crosshair.enabled = x["enabled"].get<bool>();
        if (x.contains("current") || x.contains("customProfiles"))
        {
            // Profile format: working set + named snapshots.
            if (x.contains("activeProfile"))
                crosshairProfile = x["activeProfile"].get<std::string>();
            if (x.contains("current"))
                readCrosshairSettings(x["current"], crosshair);
            crosshairCustom.clear();
            if (x.contains("customProfiles") && x["customProfiles"].is_array())
            {
                for (const auto& entry : x["customProfiles"])
                {
                    if (crosshairCustom.size() >= 5 || !entry.contains("name"))
                        continue;
                    NamedCrosshair nc;
                    nc.name = entry["name"].get<std::string>();
                    if (nc.name.empty() || nc.name.size() > 24)
                        continue;
                    if (entry.contains("settings"))
                        readCrosshairSettings(entry["settings"], nc.settings);
                    crosshairCustom.push_back(nc);
                }
            }
            // A profile pointing at a missing snapshot falls back to Default.
            if (crosshairProfile != "Default")
            {
                bool found = false;
                for (const auto& nc : crosshairCustom)
                    if (nc.name == crosshairProfile)
                    {
                        found = true;
                        break;
                    }
                if (!found)
                    crosshairProfile = "Default";
            }
        }
        else
        {
            // Flat format (previous iteration): the object IS the working set.
            readCrosshairSettings(x, crosshair);
            crosshairProfile = "Default";
        }
    }
    else
    {
        // Legacy tick-crosshair migration (removed system, read once).
        if (legacyCrosshairOn)
            crosshair.enabled = true;
        if (hasLegacyCrosshairColor)
            crosshair.color = legacyCrosshairColor;
    }
    if (j.contains("performance"))
    {
        const auto& p = j["performance"];
        if (p.contains("vsync")) vsync = p["vsync"].get<bool>();
        if (p.contains("maxFpsEnabled")) maxFpsEnabled = p["maxFpsEnabled"].get<bool>();
        if (p.contains("fpsCap")) fpsCap = p["fpsCap"].get<int>();
        if (p.contains("showLatency")) showLatency = p["showLatency"].get<bool>();
        if (p.contains("fastPreprocess")) fastPreprocess = p["fastPreprocess"].get<bool>();
    }
    if (j.contains("inference"))
    {
        const auto& i = j["inference"];
        if (i.contains("backend")) backend = i["backend"].get<std::string>();
        if (i.contains("modelPath")) modelPath = i["modelPath"].get<std::string>();
        if (i.contains("enginePath")) enginePath = i["enginePath"].get<std::string>();
        if (i.contains("inputWidth")) inputWidth = i["inputWidth"].get<int>();
        if (i.contains("inputHeight")) inputHeight = i["inputHeight"].get<int>();
        if (i.contains("iouThreshold")) iouThreshold = i["iouThreshold"].get<float>();
    }

    // Version 2 makes FOV one unambiguous value: the side of the centered
    // square that is captured, inferred, previewed and targeted. Legacy
    // configs used an unrelated 500x500 capture and treated FOV as a radius,
    // which made the UI disagree with what tracking actually saw.
    fovSize = std::clamp(fovSize, 10, 600);
    captureWidth = fovSize;
    captureHeight = fovSize;
    trackingSpeed = std::clamp(trackingSpeed, 1, 300);
    trackingDamp = std::clamp(trackingDamp, 0, 200);
    aimZone = std::clamp(aimZone, 0, 2);
    aimOffsetX = std::clamp(aimOffsetX, -150, 150);
    aimOffsetY = std::clamp(aimOffsetY, -150, 150);
    maxPixelsPerTick = std::clamp(maxPixelsPerTick, 20.0f, 160.0f);
    deadzone = std::clamp(deadzone, 0.5f, 12.0f);
    gamepadStickScale = std::clamp(gamepadStickScale, 20.0f, 600.0f);
    piPort = std::clamp(piPort, 0, 65535);
    // Hold key: the string is the single source of truth. Older configs
    // (and hand edits) disagree with the stored VK code, which silently
    // disables hold-to-activate (the classic "lock-on does nothing").
    if (holdKey == "ctrl") holdVirtualKey = 0x11;
    else if (holdKey == "alt") holdVirtualKey = 0x12;
    else if (holdKey == "middle") holdVirtualKey = 0x04;
    else if (holdKey == "side4") holdVirtualKey = 0x05;
    else if (holdKey == "side5") holdVirtualKey = 0x06;
    else if (holdKey == "none") holdVirtualKey = 0;
    else { holdKey = "shift"; holdVirtualKey = 0x10; }
    holdVirtualKey = std::clamp(holdVirtualKey, 0, 254);
    fpsCap = std::clamp(fpsCap, 30, 1000);
    triggerDelayMs = std::clamp(triggerDelayMs, 0, 250);
    uiTheme = std::clamp(uiTheme, 0, 4);
    monitorIndex = std::max(0, monitorIndex);
    sanitizeCrosshair(crosshair);

    if (version < 3)
    {
        if (holdKey == "ctrl") holdVirtualKey = 0x11;
        else if (holdKey == "alt") holdVirtualKey = 0x12;
        else if (holdKey == "middle") holdVirtualKey = 0x04;
        else if (holdKey == "side4") holdVirtualKey = 0x05;
        else if (holdKey == "side5") holdVirtualKey = 0x06;
        else holdVirtualKey = 0x10;
        modelPath = "reference-best.onnx";
    }
    if (version < 4)
    {
        maxFpsEnabled = true;
        fpsCap = std::max(fpsCap, 240);
    }
    if (version < 5)
    {
        // Preserve the old box-relative aim position by selecting the closest
        // semantic zone, then give existing speed values noticeably more headroom.
        if (aimPoint < 28) aimZone = 0;
        else if (aimPoint < 47) aimZone = 1;
        else aimZone = 2;
        aimOffsetX = 0;
        aimOffsetY = 0;
        maxPixelsPerTick = std::max(maxPixelsPerTick, 120.0f);
        if (fpsCap == 240) fpsCap = 1000;
    }

    // Do not unexpectedly open a capture window or move the pointer when a
    // pre-v2 configuration is first migrated.
    if (version < 2)
    {
        showScreenCapture = false;
        trackingEnabled = false;
    }
}

void Settings::load(const std::filesystem::path& path)
{
    std::ifstream in(path);
    if (!in)
    {
        Logger::warn("config.json not found at " + path.string() + " - using defaults");
        return;
    }
    try
    {
        nlohmann::json j;
        in >> j;
        fromJson(j);
        Logger::info("Loaded config from " + path.string());
    }
    catch (const std::exception& e)
    {
        Logger::error(std::string("Failed to parse config: ") + e.what());
    }
}

void Settings::save(const std::filesystem::path& path) const
{
    std::ofstream out(path);
    if (!out)
    {
        Logger::error("Failed to write config to " + path.string());
        return;
    }
    out << toJson().dump(4);
    Logger::info("Saved config to " + path.string());
}

} // namespace ua
