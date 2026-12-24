// What PPSSPP asks of the program around it. Most of it is about menus, phones and stores there are none of here.
#include "audio.h"
#include "common.h"
#include "core.h"
#include "video.h"

#include "Common/GPU/OpenGL/GLRenderManager.h"
#include "Common/GPU/ShaderTranslation.h"
#include "Common/Input/InputState.h"
#include "Common/System/NativeApp.h"
#include "Common/System/Request.h"
#include "Common/System/System.h"
#include "Common/VR/PPSSPPVR.h"

#include <cstring>

std::string System_GetProperty(SystemProperty prop)
{
  switch (prop)
  {
    case SYSPROP_NAME: return "Linux";
    case SYSPROP_LANGREGION: return "en_US";
    default: return "";
  }
}

std::vector<std::string> System_GetPropertyStringVec(SystemProperty) { return {}; }

int64_t System_GetPropertyInt(SystemProperty prop)
{
  switch (prop)
  {
    case SYSPROP_AUDIO_SAMPLE_RATE: return 44100;
    case SYSPROP_DEVICE_TYPE: return DEVICE_TYPE_DESKTOP;
    case SYSPROP_DISPLAY_COUNT: return 1;
    case SYSPROP_SYSTEMVERSION: return 31;
    default: return -1;
  }
}

float System_GetPropertyFloat(SystemProperty prop)
{
  switch (prop)
  {
    case SYSPROP_DISPLAY_REFRESH_RATE: return float(pogue::video::Window() ? pogue::video::DisplayRate() : 60);
    case SYSPROP_DISPLAY_SAFE_INSET_LEFT:
    case SYSPROP_DISPLAY_SAFE_INSET_RIGHT:
    case SYSPROP_DISPLAY_SAFE_INSET_TOP:
    case SYSPROP_DISPLAY_SAFE_INSET_BOTTOM: return 0;
    default: return -1;
  }
}

bool System_GetPropertyBool(SystemProperty prop) { return prop == SYSPROP_CAN_JIT; }

void System_Toast(std::string_view text) { pogue::Log("message: %.*s", int(text.size()), text.data()); }
void System_ShowKeyboard() {}
void System_Vibrate(int) {}
void System_LaunchUrl(LaunchUrlType, std::string_view) {}
void System_RunOnMainThread(std::function<void()>) {}
bool System_MakeRequest(SystemRequestType, int, const std::string&, const std::string&, int64_t, int64_t) { return false; }
PermissionStatus System_GetPermissionStatus(SystemPermission) { return PERMISSION_STATUS_GRANTED; }
void System_AskForPermission(SystemPermission) {}
void System_Notify(SystemNotification) {}
std::vector<std::string> System_GetCameraDeviceList() { return {}; }
bool System_AudioRecordingIsAvailable() { return false; }
bool System_AudioRecordingState() { return false; }
void System_PostUIMessage(UIMessage, std::string_view) {}
void System_AudioGetDebugStats(char* text, size_t size) { if (text && size) *text = 0; }
void System_AudioClear() {}
void System_AudioPushSamples(const int32_t* samples, int frames, float) { if (samples && frames > 0) pogue::audio::Add(samples, size_t(frames)); }

void NativeFrame(GraphicsContext*) {}
void NativeResized() {}
bool NativeSaveSecret(std::string_view, std::string_view) { return false; }
std::string NativeLoadSecret(std::string_view) { return ""; }

// No debugger, and no filters for the picture in another language than the card's
void ClearDisassemblyCache() {}
bool TranslateShader(std::string*, ShaderLanguage, const ShaderLanguageDesc&, TranslatedShaderMetadata*, std::string, ShaderLanguage, ShaderStage, std::string*)
{
  return false;
}

// No headsets either
bool IsVREnabled() { return false; }
void GetVRResolutionPerEye(int*, int*) {}
void PreprocessVulkanStepVR(VKRStep*) {}
void SetVRCompat(VRCompatFlag, long) {}
bool StartVRRender() { return false; }
int GetVRPassesCount() { return 1; }
bool IsPassthroughSupported() { return false; }
bool IsBigScreenVRMode() { return false; }
bool IsFlatVRGame() { return false; }
bool IsFlatVRScene() { return true; }
bool IsGameVRScene() { return false; }
bool IsImmersiveVRMode() { return false; }
bool Is2DVRObject(float*, bool) { return false; }
bool IsProjection2D(const float*) { return false; }
float GetWorldUnitsPerMeter() { return 1; }
void UpdateVRParams(float*) {}
void UpdateVRProjection(float*, float*) {}
void UpdateVRView(float*, float*) {}
void UpdateVRViewMatrices() {}
