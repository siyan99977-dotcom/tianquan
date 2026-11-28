LOCAL_PATH := $(call my-dir)

# Prebuilt curl + OpenSSL must be compiled for the same Android ABI.
include $(CLEAR_VARS)
LOCAL_MODULE := hx_curl
LOCAL_SRC_FILES := third_party/libcurl.a
include $(PREBUILT_STATIC_LIBRARY)
include $(CLEAR_VARS)
LOCAL_MODULE := hx_ssl
LOCAL_SRC_FILES := third_party/libssl.a
include $(PREBUILT_STATIC_LIBRARY)
include $(CLEAR_VARS)
LOCAL_MODULE := hx_crypto
LOCAL_SRC_FILES := third_party/libcrypto.a
include $(PREBUILT_STATIC_LIBRARY)



include $(CLEAR_VARS)
LOCAL_MODULE := hx_island

LOCAL_CFLAGS := -std=c17
LOCAL_CFLAGS += -fvisibility=hidden
LOCAL_CPPFLAGS := -std=c++17 -DHX_PLATFORM_APP
LOCAL_CPPFLAGS += -fvisibility=hidden

LOCAL_CPPFLAGS += -DVK_USE_PLATFORM_ANDROID_KHR
LOCAL_CPPFLAGS += -DIMGUI_IMPL_VULKAN_NO_PROTOTYPES
LOCAL_CPPFLAGS += -DIMGUI_DISABLE_DEBUG_TOOLS #禁用imgui调试工具
LOCAL_ASFLAGS += -I$(LOCAL_PATH)/include

#引入头文件到全局#
LOCAL_C_INCLUDES += $(LOCAL_PATH)/third_party/include
LOCAL_C_INCLUDES += $(LOCAL_PATH)/include
LOCAL_C_INCLUDES += $(LOCAL_PATH)/include/Android_draw
LOCAL_C_INCLUDES += $(LOCAL_PATH)/include/Android_draw
LOCAL_C_INCLUDES += $(LOCAL_PATH)/include/ImGui
LOCAL_C_INCLUDES += $(LOCAL_PATH)/include/Vulkan



LOCAL_SRC_FILES := src/main.cpp
LOCAL_SRC_FILES += src/android_compat.cpp
LOCAL_SRC_FILES += src/Android_draw/draw_Gui.cpp
LOCAL_SRC_FILES += src/hx_stub.cpp
LOCAL_SRC_FILES += src/hx_actions.cpp
LOCAL_SRC_FILES += src/hx_player.cpp
LOCAL_SRC_FILES += src/hx_online.cpp
LOCAL_SRC_FILES += src/hx_notify.cpp
LOCAL_SRC_FILES += src/hx_net.cpp
LOCAL_SRC_FILES += src/hx_sys.cpp
LOCAL_SRC_FILES += src/hx_lyric.cpp
LOCAL_SRC_FILES += src/hx_weather.cpp
LOCAL_SRC_FILES += src/hx_privacy.cpp
LOCAL_SRC_FILES += src/hx_keys.cpp
LOCAL_SRC_FILES += src/hx_touchguard.cpp
LOCAL_SRC_FILES += src/hx_settings.cpp
LOCAL_SRC_FILES += src/hx_http.cpp
LOCAL_SRC_FILES += src/hx_blur.cpp
LOCAL_SRC_FILES += src/HxRemoteRules.cpp
LOCAL_SRC_FILES += src/ImGui/TouchHelperA.cpp
LOCAL_SRC_FILES += src/ImGui/AndroidImgui.cpp
LOCAL_SRC_FILES += src/ImGui/my_imgui_impl_android.cpp
LOCAL_SRC_FILES += src/ImGui/stb_image.cpp
LOCAL_SRC_FILES += src/Vulkan/GraphicsManager.cpp
LOCAL_SRC_FILES += src/Vulkan/VulkanGraphics.cpp
LOCAL_SRC_FILES += src/Vulkan/vulkan_wrapper.cpp
LOCAL_SRC_FILES += src/ImGui/imgui.cpp
LOCAL_SRC_FILES += src/ImGui/imgui_draw.cpp
LOCAL_SRC_FILES += src/ImGui/imgui_tables.cpp
LOCAL_SRC_FILES += src/ImGui/imgui_widgets.cpp
LOCAL_SRC_FILES += src/ImGui/imgui_impl_vulkan.cpp
LOCAL_SRC_FILES += src/ImGui/embedded_assets.S
    


LOCAL_STATIC_LIBRARIES += hx_curl hx_ssl hx_crypto
LOCAL_LDLIBS := -llog -landroid -lz -ldl -laaudio -lmediandk

include $(BUILD_EXECUTABLE) #可执行文件
