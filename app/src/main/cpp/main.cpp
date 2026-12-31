#include <jni.h>
#include <android/log.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_android.h>

#include "fldata/bar.h"
#include "fldata/campaign.h"
#include "fldata/dealer.h"
#include "fldata/docking.h"
#include "fldata/faction.h"
#include "fldata/flight.h"
#include "fldata/geometry.h"
#include "fldata/ini.h"
#include "fldata/jump.h"
#include "fldata/material.h"
#include "fldata/newgame.h"
#include "fldata/npc.h"
#include "fldata/population.h"
#include "fldata/resource.h"
#include "fldata/settings.h"
#include "fldata/system.h"
#include "fldata/tradelane.h"
#include "fldata/trade.h"
#include "fldata/vfs.h"
#include "audio_android.h"
#include "ship_shaders.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#define LOG_TAG "FLANDROID"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {

std::atomic<bool> g_running{false};
std::atomic<bool> g_resizeRequested{false};
std::atomic<uint32_t> g_windowWidth{0};
std::atomic<uint32_t> g_windowHeight{0};
std::atomic<uint64_t> g_frameCount{0};
std::thread g_thread;
std::mutex g_infoMutex;
std::string g_gpuInfo;
std::string g_sceneInfo;
std::string g_combatInfo;
std::mutex g_pathMutex;
std::string g_modelPath;
std::string g_materialPath;
std::string g_importRoot;
std::mutex g_flightMutex;
fldata::flight::State g_flight;
fldata::docking::State g_dock;
int g_targetIndex = -1;
std::atomic<bool> g_cmdTarget{false};
std::atomic<bool> g_mapOpen{false};
std::atomic<int> g_mapTargetRequest{-1};
std::mutex g_mapMutex;
std::string g_mapSystemSnapshot;
std::string g_mapUniverseSnapshot;
std::string g_mapCurrentNick;
std::atomic<bool> g_cmdDock{false};
std::atomic<bool> g_cmdLaunch{false};
std::atomic<bool> g_cmdJump{false};
std::atomic<bool> g_cmdTradelane{false};
std::atomic<bool> g_fireHeld{false};
std::atomic<bool> g_campaignTeleportReady{false};
std::atomic<float> g_campaignTeleportX{0.0f}, g_campaignTeleportY{0.0f}, g_campaignTeleportZ{0.0f};
float g_homeSpawnPos[3] = {0.0f, 300.0f, 2400.0f};
float g_homeSpawnYaw = 0.0f;
// NPC patrol/combat state, owned by the render thread.
fldata::npc::World g_npcWorld;
bool g_npcCatalogLoaded = false;
fldata::npc::Catalog g_npcCatalog;
// Retail encounter population for the loaded system, owned by the render thread.
fldata::population::SystemPopulation g_population;
fldata::population::Spawner g_spawner;
// Tradelane graph + transit state, owned by the render thread (guarded by g_flightMutex).
fldata::tradelane::RingGraph g_ringGraph;
fldata::tradelane::TransitState g_tradelane;
// Jump sequence state, owned by the render thread.
fldata::jump::State g_jump;
float g_jumpStartPos[3] = {0, 0, 0};
std::string g_jumpOriginSystem;
float g_jumpOriginYaw = 0.0f;
float g_jumpOriginPitch = 0.0f;
float g_jumpFade = 0.0f;  // 0..1 flash/tunnel overlay driven in renderFrame
float g_jumpArrivalFade = 0.0f;
int g_jumpCount = 0;
std::atomic<bool> g_devNearGate{false};
std::atomic<bool> g_devNearLane{false};
std::string g_targetInfo;
std::string g_baseInfo;
std::string g_deathInfo;
std::string g_savePath;
std::mutex g_tradeMutex;
std::mutex g_settingsMutex;
fldata::settings::Settings g_settings;
std::string g_settingsNotice;
std::atomic<bool> g_paused{false};
std::atomic<bool> g_graphicsDirty{false};
std::atomic<bool> g_newGameRequested{false};

static fldata::settings::Settings settingsCopy() {
    std::lock_guard<std::mutex> lock(g_settingsMutex);
    return g_settings;
}

static std::string settingsFilePath() {
    std::lock_guard<std::mutex> lock(g_pathMutex);
    if (g_savePath.empty()) return {};
    size_t slash = g_savePath.find_last_of('/');
    if (slash == std::string::npos) return "settings.txt";
    return g_savePath.substr(0, slash + 1) + "settings.txt";
}

static void applySettingsLive(const fldata::settings::Settings& s) {
    AndroidAudio::setVolume(s.masterVolume);
    AndroidAudio::setMuted(s.muted);
    AndroidAudio::setBusVolumes(s.musicVolume, s.sfxVolume);
}
fldata::faction::Db g_factions;
fldata::trade::PlayerState g_playerState;
int g_repVersion = 0;
std::string g_repNotice;
std::string g_barNotice;
std::vector<fldata::bar::BarNpc> g_barNpcs;
std::string g_barBase;
int g_barVersion = 0;
std::unordered_map<std::string, unsigned> g_barVisits;
std::string g_dockedBase;
fldata::campaign::Mission g_campaignMission;
fldata::newgame::NewCharacter g_newCharacter;
fldata::campaign::Interpreter g_campaignInterpreter;
bool g_campaignDataLoaded = false;
bool g_campaignInitialized = false;
std::string g_campaignDockBase;
int g_targetAttitude = 0;

static const char* attitudeLabel(fldata::faction::Attitude a);
static float repForLocked(const std::string& factionNick);
std::vector<fldata::trade::Commodity> g_market;
std::string g_marketBase;
std::string g_tradeNotice;
int g_marketVersion = 0;
std::string g_missionNotice;
std::vector<fldata::mission::Offer> g_missionOffers;
int g_missionVersion = 0;
int g_pendingMissionAction = -1;
int g_pendingMissionOffer = -1;
std::vector<fldata::dealer::ShipOffer> g_shipOffers;
std::vector<fldata::dealer::EquipOffer> g_equipOffers;
std::string g_dealerBase;
std::string g_dealerNotice;
int g_dealerVersion = 0;
int g_repairKitPrice = 200;
int g_shipTradeInValue = 0;
std::string g_shipStockShieldNick;
int g_pendingDealerAction = 0;  // 1 buy ship, 2 buy/mount equipment, 3 repair, 4/5 sell
int g_pendingDealerIndex = -1;
fldata::npc::WeaponSpec g_stockWeapon;
fldata::npc::ShieldSpec g_stockShield;
int g_stockGunCount = 1;
bool g_stockCaptured = false;
// Render thread only: swap the player model on the next frame after a ship purchase.
bool g_shipReloadRequested = false;
std::string g_shipReloadModelPath;
std::string g_shipReloadMaterialPath;
std::vector<std::string> g_recentKills;
bool g_missionBoardOpen = false;
int g_cargoCapacity = 0;
float g_targetScreen[5] = {0, 0, 0, 0, 0};
int g_dockPhase = 0;
constexpr float kDockSurfaceRange = 500.0f;
std::atomic<float> g_inputSteerX{0.0f};
std::atomic<float> g_inputSteerY{0.0f};
std::atomic<float> g_inputThrottle{0.0f};
std::string g_flightInfo;
constexpr float kNearPlane = 5.0f;
constexpr float kFarPlane = 300000.0f;
constexpr int kStarCount = 900;

inline bool jumpActive() { return g_jump.phase == fldata::jump::Phase::Approach; }

const char* vkResultName(VkResult r) {
    switch (r) {
        case VK_SUCCESS: return "VK_SUCCESS";
        case VK_NOT_READY: return "VK_NOT_READY";
        case VK_TIMEOUT: return "VK_TIMEOUT";
        case VK_EVENT_SET: return "VK_EVENT_SET";
        case VK_EVENT_RESET: return "VK_EVENT_RESET";
        case VK_INCOMPLETE: return "VK_INCOMPLETE";
        case VK_ERROR_OUT_OF_HOST_MEMORY: return "VK_ERROR_OUT_OF_HOST_MEMORY";
        case VK_ERROR_OUT_OF_DEVICE_MEMORY: return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
        case VK_ERROR_INITIALIZATION_FAILED: return "VK_ERROR_INITIALIZATION_FAILED";
        case VK_ERROR_DEVICE_LOST: return "VK_ERROR_DEVICE_LOST";
        case VK_ERROR_MEMORY_MAP_FAILED: return "VK_ERROR_MEMORY_MAP_FAILED";
        case VK_ERROR_LAYER_NOT_PRESENT: return "VK_ERROR_LAYER_NOT_PRESENT";
        case VK_ERROR_EXTENSION_NOT_PRESENT: return "VK_ERROR_EXTENSION_NOT_PRESENT";
        case VK_ERROR_FEATURE_NOT_PRESENT: return "VK_ERROR_FEATURE_NOT_PRESENT";
        case VK_ERROR_INCOMPATIBLE_DRIVER: return "VK_ERROR_INCOMPATIBLE_DRIVER";
        case VK_ERROR_TOO_MANY_OBJECTS: return "VK_ERROR_TOO_MANY_OBJECTS";
        case VK_ERROR_FORMAT_NOT_SUPPORTED: return "VK_ERROR_FORMAT_NOT_SUPPORTED";
        case VK_ERROR_SURFACE_LOST_KHR: return "VK_ERROR_SURFACE_LOST_KHR";
        case VK_ERROR_NATIVE_WINDOW_IN_USE_KHR: return "VK_ERROR_NATIVE_WINDOW_IN_USE_KHR";
        case VK_SUBOPTIMAL_KHR: return "VK_SUBOPTIMAL_KHR";
        case VK_ERROR_OUT_OF_DATE_KHR: return "VK_ERROR_OUT_OF_DATE_KHR";
        case VK_ERROR_INCOMPATIBLE_DISPLAY_KHR: return "VK_ERROR_INCOMPATIBLE_DISPLAY_KHR";
        case VK_ERROR_VALIDATION_FAILED_EXT: return "VK_ERROR_VALIDATION_FAILED_EXT";
        default: return "VK_ERROR_UNKNOWN";
    }
}

bool vkOk(VkResult r, const char* what) {
    if (r == VK_SUCCESS) return true;
    LOGE("%s failed: %s (%d)", what, vkResultName(r), static_cast<int>(r));
    return false;
}

void setGpuInfo(const std::string& info) {
    std::lock_guard<std::mutex> lock(g_infoMutex);
    g_gpuInfo = info;
}

void setSceneInfo(const std::string& info) {
    std::lock_guard<std::mutex> lock(g_infoMutex);
    g_sceneInfo = info;
}

bool extensionSupported(const std::vector<VkExtensionProperties>& exts, const char* name) {
    for (const auto& e : exts) {
        if (std::strcmp(e.extensionName, name) == 0) return true;
    }
    return false;
}

struct Vertex {
    float pos[3];
    float normal[3];
    float uv[2];
};

struct GpuTexture {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkDescriptorSet descriptor = VK_NULL_HANDLE;
    size_t bytes = 0;
};

struct GpuMaterial {
    float color[4] = {1, 1, 1, 1};
    uint32_t texture = 0;
};

struct DrawCmd {
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    uint32_t material = 0;
    int objectId = 0;  // 0 ship, 1 station (unused), 2 starfield, 3 Li01 instance
    uint32_t instance = UINT32_MAX;
    int npcType = -1;  // objectId 4: ship model type (fighter/elite/freighter/transport)
    int starBucket = -1;  // objectId 2: 0..9 density bucket
};

struct SystemInstance {
    float model[16];
    float rot[9];  // row-major rotation (matches shader normal basis rows)
    float center[3];
    float radius = 1.0f;
};

struct SystemObjectInfo {
    std::string nickname;
    std::string archetype;
    std::string archetypeType;
    std::string base;
    int idsName = 0;
    bool dockable = false;
    bool isJumpGate = false;
    bool isJumpHole = false;
    std::string gotoSystem;
    std::string gotoObject;
    std::string gotoEffect;
    bool isTradelaneRing = false;
    std::string prevRing;
    std::string nextRing;
    std::string tradelaneSpaceName;
    float pos[3] = {0, 0, 0};
    float radius = 1.0f;
    float solarRadius = 0.0f;
};

struct Renderer {
    VkInstance instance = VK_NULL_HANDLE;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queueFamily = 0;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkFormat depthFormat = VK_FORMAT_UNDEFINED;
    VkExtent2D extent{0, 0};
    VkExtent2D sceneExtent{0, 0};
    VkSampleCountFlagBits sceneSamples = VK_SAMPLE_COUNT_1_BIT;
    std::vector<VkImage> swapImages;
    VkRenderPass renderPass = VK_NULL_HANDLE;
    VkFramebuffer sceneFramebuffer = VK_NULL_HANDLE;
    VkImage sceneColorImage = VK_NULL_HANDLE;
    VkDeviceMemory sceneColorMemory = VK_NULL_HANDLE;
    VkImageView sceneColorView = VK_NULL_HANDLE;
    VkImage sceneResolveImage = VK_NULL_HANDLE;
    VkDeviceMemory sceneResolveMemory = VK_NULL_HANDLE;
    VkImageView sceneResolveView = VK_NULL_HANDLE;
    VkImage depthImage = VK_NULL_HANDLE;
    VkDeviceMemory depthMemory = VK_NULL_HANDLE;
    VkImageView depthView = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkDescriptorSetLayout descriptorLayout = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;
    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    VkSemaphore imageAvailable = VK_NULL_HANDLE;
    VkSemaphore renderFinished = VK_NULL_HANDLE;
    VkFence inFlight = VK_NULL_HANDLE;
    uint32_t indexCount = 0;
    std::vector<GpuTexture> textures;
    std::vector<GpuMaterial> materials;
    std::vector<DrawCmd> draws;
    std::vector<SystemInstance> instances;
    std::vector<SystemObjectInfo> systemObjects;
    size_t textureBytes = 0;
    uint32_t systemTrisLoaded = 0;
    uint32_t systemDrawRefs = 0;
    uint32_t drawnCalls = 0;
    uint32_t drawnTris = 0;
    VkBuffer vertexBuffer = VK_NULL_HANDLE;
    VkDeviceMemory vertexMemory = VK_NULL_HANDLE;
    VkBuffer indexBuffer = VK_NULL_HANDLE;
    VkDeviceMemory indexMemory = VK_NULL_HANDLE;
    float center[3] = {0, 0, 0};
    float radius = 1.0f;
    float stationCenter[3] = {0, 0, 0};
    float stationRadius = 1.0f;
    uint32_t shipTris = 0;
    uint32_t stationTris = 0;
    int starMaterialSlot = -1;
    int projectileMatNpc = -1;
    int projectileMatPlayer = -1;
    int projectileMatExplosion = -1;
    std::vector<DrawCmd> npcModelDraws[4];
    float npcModelCenter[4][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
    float npcModelRadius[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    std::array<SystemInstance, fldata::npc::kMaxNpcs> npcInstances{};
    bool npcLoaded = false;
    bool modelLoaded = false;
};

void destroySceneResources(Renderer& r) {
    if (r.pipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(r.device, r.pipeline, nullptr);
        r.pipeline = VK_NULL_HANDLE;
    }
    if (r.sceneFramebuffer != VK_NULL_HANDLE) {
        vkDestroyFramebuffer(r.device, r.sceneFramebuffer, nullptr);
        r.sceneFramebuffer = VK_NULL_HANDLE;
    }
    auto destroyView = [&](VkImageView& v) {
        if (v != VK_NULL_HANDLE) { vkDestroyImageView(r.device, v, nullptr); v = VK_NULL_HANDLE; }
    };
    auto destroyImage = [&](VkImage& img, VkDeviceMemory& mem) {
        if (img != VK_NULL_HANDLE) { vkDestroyImage(r.device, img, nullptr); img = VK_NULL_HANDLE; }
        if (mem != VK_NULL_HANDLE) { vkFreeMemory(r.device, mem, nullptr); mem = VK_NULL_HANDLE; }
    };
    destroyView(r.sceneColorView);
    destroyImage(r.sceneColorImage, r.sceneColorMemory);
    destroyView(r.sceneResolveView);
    destroyImage(r.sceneResolveImage, r.sceneResolveMemory);
    destroyView(r.depthView);
    destroyImage(r.depthImage, r.depthMemory);
    if (r.renderPass != VK_NULL_HANDLE) {
        vkDestroyRenderPass(r.device, r.renderPass, nullptr);
        r.renderPass = VK_NULL_HANDLE;
    }
}

void destroySwapchainResources(Renderer& r) {
    destroySceneResources(r);
    r.swapImages.clear();
    if (r.swapchain != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(r.device, r.swapchain, nullptr);
        r.swapchain = VK_NULL_HANDLE;
    }
}

void destroyRenderer(Renderer& r) {
    if (r.device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(r.device);
        destroySwapchainResources(r);
        if (r.vertexBuffer != VK_NULL_HANDLE) vkDestroyBuffer(r.device, r.vertexBuffer, nullptr);
        if (r.vertexMemory != VK_NULL_HANDLE) vkFreeMemory(r.device, r.vertexMemory, nullptr);
        if (r.indexBuffer != VK_NULL_HANDLE) vkDestroyBuffer(r.device, r.indexBuffer, nullptr);
        if (r.indexMemory != VK_NULL_HANDLE) vkFreeMemory(r.device, r.indexMemory, nullptr);
        for (const GpuTexture& t : r.textures) {
            if (t.view != VK_NULL_HANDLE) vkDestroyImageView(r.device, t.view, nullptr);
            if (t.image != VK_NULL_HANDLE) vkDestroyImage(r.device, t.image, nullptr);
            if (t.memory != VK_NULL_HANDLE) vkFreeMemory(r.device, t.memory, nullptr);
        }
        r.textures.clear();
        if (r.sampler != VK_NULL_HANDLE) vkDestroySampler(r.device, r.sampler, nullptr);
        if (r.descriptorPool != VK_NULL_HANDLE) vkDestroyDescriptorPool(r.device, r.descriptorPool, nullptr);
        if (r.descriptorLayout != VK_NULL_HANDLE) vkDestroyDescriptorSetLayout(r.device, r.descriptorLayout, nullptr);
        if (r.pipelineLayout != VK_NULL_HANDLE) vkDestroyPipelineLayout(r.device, r.pipelineLayout, nullptr);
        if (r.inFlight != VK_NULL_HANDLE) vkDestroyFence(r.device, r.inFlight, nullptr);
        if (r.renderFinished != VK_NULL_HANDLE) vkDestroySemaphore(r.device, r.renderFinished, nullptr);
        if (r.imageAvailable != VK_NULL_HANDLE) vkDestroySemaphore(r.device, r.imageAvailable, nullptr);
        if (r.commandPool != VK_NULL_HANDLE) vkDestroyCommandPool(r.device, r.commandPool, nullptr);
        vkDestroyDevice(r.device, nullptr);
    }
    if (r.surface != VK_NULL_HANDLE && r.instance != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(r.instance, r.surface, nullptr);
    }
    if (r.instance != VK_NULL_HANDLE) {
        vkDestroyInstance(r.instance, nullptr);
    }
    r = Renderer{};
}

bool createInstance(Renderer& r) {
    uint32_t extCount = 0;
    VkResult res = vkEnumerateInstanceExtensionProperties(nullptr, &extCount, nullptr);
    if (!vkOk(res, "vkEnumerateInstanceExtensionProperties(count)")) return false;
    std::vector<VkExtensionProperties> available(extCount);
    if (extCount > 0) {
        res = vkEnumerateInstanceExtensionProperties(nullptr, &extCount, available.data());
        if (!vkOk(res, "vkEnumerateInstanceExtensionProperties(list)")) return false;
    }
    const char* wanted[] = {
        VK_KHR_SURFACE_EXTENSION_NAME,
        VK_KHR_ANDROID_SURFACE_EXTENSION_NAME,
    };
    std::vector<const char*> enabled;
    for (const char* name : wanted) {
        if (!extensionSupported(available, name)) {
            LOGE("Missing required instance extension: %s", name);
            setGpuInfo(std::string("Error: missing Vulkan instance extension ") + name);
            return false;
        }
        enabled.push_back(name);
    }

    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "FreelancerVulkanSpike";
    appInfo.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.pEngineName = "freelancer-android";
    appInfo.engineVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.apiVersion = VK_API_VERSION_1_1;

    VkInstanceCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ci.pApplicationInfo = &appInfo;
    ci.enabledExtensionCount = static_cast<uint32_t>(enabled.size());
    ci.ppEnabledExtensionNames = enabled.data();
    res = vkCreateInstance(&ci, nullptr, &r.instance);
    return vkOk(res, "vkCreateInstance");
}

bool createSurface(Renderer& r, ANativeWindow* window) {
    VkAndroidSurfaceCreateInfoKHR ci{};
    ci.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
    ci.window = window;
    return vkOk(vkCreateAndroidSurfaceKHR(r.instance, &ci, nullptr, &r.surface),
                "vkCreateAndroidSurfaceKHR");
}

bool pickPhysicalDevice(Renderer& r) {
    uint32_t count = 0;
    VkResult res = vkEnumeratePhysicalDevices(r.instance, &count, nullptr);
    if (!vkOk(res, "vkEnumeratePhysicalDevices(count)")) return false;
    if (count == 0) {
        LOGE("No Vulkan physical devices");
        setGpuInfo("Error: no Vulkan physical device");
        return false;
    }
    std::vector<VkPhysicalDevice> devices(count);
    res = vkEnumeratePhysicalDevices(r.instance, &count, devices.data());
    if (!vkOk(res, "vkEnumeratePhysicalDevices(list)")) return false;

    for (VkPhysicalDevice dev : devices) {
        uint32_t qCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(dev, &qCount, nullptr);
        std::vector<VkQueueFamilyProperties> families(qCount);
        vkGetPhysicalDeviceQueueFamilyProperties(dev, &qCount, families.data());
        for (uint32_t i = 0; i < qCount; ++i) {
            if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0) continue;
            VkBool32 present = VK_FALSE;
            res = vkGetPhysicalDeviceSurfaceSupportKHR(dev, i, r.surface, &present);
            if (res == VK_SUCCESS && present == VK_TRUE) {
                r.physicalDevice = dev;
                r.queueFamily = i;
                return true;
            }
        }
    }
    LOGE("No Vulkan device with graphics + present queue");
    setGpuInfo("Error: no Vulkan device with graphics + present queue");
    return false;
}

bool createLogicalDevice(Renderer& r, bool enableDriverProperties) {
    float priority = 1.0f;
    VkDeviceQueueCreateInfo qci{};
    qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qci.queueFamilyIndex = r.queueFamily;
    qci.queueCount = 1;
    qci.pQueuePriorities = &priority;

    std::vector<const char*> exts = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    if (enableDriverProperties) {
        exts.push_back(VK_KHR_DRIVER_PROPERTIES_EXTENSION_NAME);
    }
    VkPhysicalDeviceFeatures features{};
    VkDeviceCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    ci.queueCreateInfoCount = 1;
    ci.pQueueCreateInfos = &qci;
    ci.enabledExtensionCount = static_cast<uint32_t>(exts.size());
    ci.ppEnabledExtensionNames = exts.data();
    ci.pEnabledFeatures = &features;
    VkResult res = vkCreateDevice(r.physicalDevice, &ci, nullptr, &r.device);
    if (!vkOk(res, "vkCreateDevice")) return false;
    vkGetDeviceQueue(r.device, r.queueFamily, 0, &r.queue);
    return true;
}

VkFormat chooseFormat(const std::vector<VkSurfaceFormatKHR>& formats) {
    for (const auto& f : formats) {
        if (f.format == VK_FORMAT_R8G8B8A8_UNORM || f.format == VK_FORMAT_B8G8R8A8_UNORM) {
            return f.format;
        }
    }
    return formats.empty() ? VK_FORMAT_B8G8R8A8_UNORM : formats[0].format;
}

VkCompositeAlphaFlagBitsKHR chooseCompositeAlpha(VkCompositeAlphaFlagsKHR supported) {
    const VkCompositeAlphaFlagBitsKHR candidates[] = {
        VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
        VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
        VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
        VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
    };
    for (auto c : candidates) {
        if (supported & c) return c;
    }
    return VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
}

VkPresentModeKHR choosePresentMode(const std::vector<VkPresentModeKHR>& modes) {
    for (auto m : modes) {
        if (m == VK_PRESENT_MODE_FIFO_KHR) return m;
    }
    return modes.empty() ? VK_PRESENT_MODE_FIFO_KHR : modes[0];
}

const char* formatName(VkFormat f) {
    switch (f) {
        case VK_FORMAT_R8G8B8A8_UNORM: return "R8G8B8A8_UNORM";
        case VK_FORMAT_B8G8R8A8_UNORM: return "B8G8R8A8_UNORM";
        case VK_FORMAT_R8G8B8A8_SRGB: return "R8G8B8A8_SRGB";
        case VK_FORMAT_B8G8R8A8_SRGB: return "B8G8R8A8_SRGB";
        default: return "other";
    }
}

VkFormat chooseDepthFormat(VkPhysicalDevice pd) {
    const VkFormat candidates[] = {
        VK_FORMAT_D32_SFLOAT, VK_FORMAT_X8_D24_UNORM_PACK32,
        VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D16_UNORM,
    };
    for (VkFormat f : candidates) {
        VkFormatProperties props{};
        vkGetPhysicalDeviceFormatProperties(pd, f, &props);
        if (props.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) return f;
    }
    return VK_FORMAT_UNDEFINED;
}

uint32_t findMemoryType(const Renderer& r, uint32_t typeBits, VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties mem{};
    vkGetPhysicalDeviceMemoryProperties(r.physicalDevice, &mem);
    for (uint32_t i = 0; i < mem.memoryTypeCount; ++i) {
        if ((typeBits & (1u << i)) && (mem.memoryTypes[i].propertyFlags & properties) == properties) return i;
    }
    return UINT32_MAX;
}

bool linearBlitSupported(VkPhysicalDevice pd, VkFormat fmt) {
    VkFormatProperties props{};
    vkGetPhysicalDeviceFormatProperties(pd, fmt, &props);
    return (props.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) != 0;
}

bool createAttachment(Renderer& r, VkFormat format, VkSampleCountFlagBits samples,
                      VkImageUsageFlags usage, VkImage& image, VkDeviceMemory& memory,
                      VkImageView& view, VkImageAspectFlags aspect) {
    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = format;
    ii.extent = {r.sceneExtent.width, r.sceneExtent.height, 1};
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.samples = samples;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = usage;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (!vkOk(vkCreateImage(r.device, &ii, nullptr, &image), "vkCreateImage(scene)")) return false;
    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(r.device, image, &req);
    VkMemoryAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = findMemoryType(r, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (ai.memoryTypeIndex == UINT32_MAX ||
        !vkOk(vkAllocateMemory(r.device, &ai, nullptr, &memory), "vkAllocateMemory(scene)")) return false;
    if (!vkOk(vkBindImageMemory(r.device, image, memory, 0), "vkBindImageMemory(scene)")) return false;
    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = format;
    vi.subresourceRange.aspectMask = aspect;
    vi.subresourceRange.levelCount = 1;
    vi.subresourceRange.layerCount = 1;
    return vkOk(vkCreateImageView(r.device, &vi, nullptr, &view), "vkCreateImageView(scene)");
}

bool createRenderPass(Renderer& r) {
    const bool msaa = r.sceneSamples != VK_SAMPLE_COUNT_1_BIT;
    VkAttachmentDescription attachments[3]{};
    VkAttachmentReference colorRef{};
    colorRef.attachment = 0;
    colorRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkAttachmentReference resolveRef{};
    resolveRef.attachment = 1;
    resolveRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkAttachmentReference depthRef{};

    attachments[0].format = r.format;
    attachments[0].samples = r.sceneSamples;
    attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[0].storeOp = msaa ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
    attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachments[0].finalLayout = msaa ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
                                      : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    int depthIndex = 1;
    if (msaa) {
        attachments[1].format = r.format;
        attachments[1].samples = VK_SAMPLE_COUNT_1_BIT;
        attachments[1].loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachments[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachments[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachments[1].finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        depthIndex = 2;
    }
    attachments[depthIndex].format = r.depthFormat;
    attachments[depthIndex].samples = r.sceneSamples;
    attachments[depthIndex].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[depthIndex].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[depthIndex].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[depthIndex].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[depthIndex].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachments[depthIndex].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    depthRef.attachment = depthIndex;
    depthRef.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;
    if (msaa) subpass.pResolveAttachments = &resolveRef;
    subpass.pDepthStencilAttachment = &depthRef;

    VkSubpassDependency dep{};
    dep.srcSubpass = VK_SUBPASS_EXTERNAL;
    dep.dstSubpass = 0;
    dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dep.srcAccessMask = 0;
    dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    ci.attachmentCount = msaa ? 3u : 2u;
    ci.pAttachments = attachments;
    ci.subpassCount = 1;
    ci.pSubpasses = &subpass;
    ci.dependencyCount = 1;
    ci.pDependencies = &dep;
    return vkOk(vkCreateRenderPass(r.device, &ci, nullptr, &r.renderPass), "vkCreateRenderPass");
}

bool createSceneTargets(Renderer& r) {
    if (r.depthFormat == VK_FORMAT_UNDEFINED) r.depthFormat = chooseDepthFormat(r.physicalDevice);
    if (r.depthFormat == VK_FORMAT_UNDEFINED) {
        LOGE("No supported depth format");
        setSceneInfo("Error: no supported depth format");
        return false;
    }
    const auto cfg = settingsCopy();
    const float scale = std::max(0.5f, std::min(1.0f, cfg.renderScale));
    r.sceneExtent.width = std::max(1u, static_cast<uint32_t>(std::lround(r.extent.width * scale)));
    r.sceneExtent.height = std::max(1u, static_cast<uint32_t>(std::lround(r.extent.height * scale)));
    r.sceneSamples = VK_SAMPLE_COUNT_1_BIT;
    if (cfg.msaa) {
        VkImageFormatProperties fp{};
        VkResult c1 = vkGetPhysicalDeviceImageFormatProperties(
            r.physicalDevice, r.format, VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, 0, &fp);
        bool ok2 = c1 == VK_SUCCESS && (fp.sampleCounts & VK_SAMPLE_COUNT_2_BIT);
        VkImageFormatProperties dp{};
        VkResult c2 = vkGetPhysicalDeviceImageFormatProperties(
            r.physicalDevice, r.depthFormat, VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, 0, &dp);
        ok2 = ok2 && c2 == VK_SUCCESS && (dp.sampleCounts & VK_SAMPLE_COUNT_2_BIT);
        if (ok2) r.sceneSamples = VK_SAMPLE_COUNT_2_BIT;
        else LOGE("MSAA 2x unsupported for scene format/depth; falling back to 1x");
    }
    if (!createAttachment(r, r.format, r.sceneSamples,
                          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                          r.sceneColorImage, r.sceneColorMemory, r.sceneColorView,
                          VK_IMAGE_ASPECT_COLOR_BIT)) return false;
    if (r.sceneSamples != VK_SAMPLE_COUNT_1_BIT) {
        if (!createAttachment(r, r.format, VK_SAMPLE_COUNT_1_BIT,
                              VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                              r.sceneResolveImage, r.sceneResolveMemory, r.sceneResolveView,
                              VK_IMAGE_ASPECT_COLOR_BIT)) return false;
    }
    if (!createAttachment(r, r.depthFormat, r.sceneSamples,
                          VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                          r.depthImage, r.depthMemory, r.depthView,
                          VK_IMAGE_ASPECT_DEPTH_BIT)) return false;
    if (!createRenderPass(r)) return false;

    VkImageView fbAttachments[3]{};
    uint32_t count = 0;
    fbAttachments[count++] = r.sceneColorView;
    if (r.sceneSamples != VK_SAMPLE_COUNT_1_BIT) fbAttachments[count++] = r.sceneResolveView;
    fbAttachments[count++] = r.depthView;
    VkFramebufferCreateInfo fbCi{};
    fbCi.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fbCi.renderPass = r.renderPass;
    fbCi.width = r.sceneExtent.width;
    fbCi.height = r.sceneExtent.height;
    fbCi.layers = 1;
    fbCi.attachmentCount = count;
    fbCi.pAttachments = fbAttachments;
    if (!vkOk(vkCreateFramebuffer(r.device, &fbCi, nullptr, &r.sceneFramebuffer), "vkCreateFramebuffer(scene)"))
        return false;
    LOGI("Scene target: %ux%u (swapchain %ux%u) scale=%.2f samples=%u",
         r.sceneExtent.width, r.sceneExtent.height, r.extent.width, r.extent.height,
         scale, static_cast<unsigned>(r.sceneSamples));
    return true;
}

bool createSwapchain(Renderer& r) {
    VkSurfaceCapabilitiesKHR caps{};
    VkResult res = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(r.physicalDevice, r.surface, &caps);
    if (!vkOk(res, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR")) return false;

    uint32_t formatCount = 0;
    res = vkGetPhysicalDeviceSurfaceFormatsKHR(r.physicalDevice, r.surface, &formatCount, nullptr);
    if (!vkOk(res, "vkGetPhysicalDeviceSurfaceFormatsKHR(count)") || formatCount == 0) return false;
    std::vector<VkSurfaceFormatKHR> formats(formatCount);
    res = vkGetPhysicalDeviceSurfaceFormatsKHR(r.physicalDevice, r.surface, &formatCount, formats.data());
    if (!vkOk(res, "vkGetPhysicalDeviceSurfaceFormatsKHR(list)")) return false;
    r.format = chooseFormat(formats);

    uint32_t modeCount = 0;
    res = vkGetPhysicalDeviceSurfacePresentModesKHR(r.physicalDevice, r.surface, &modeCount, nullptr);
    if (!vkOk(res, "vkGetPhysicalDeviceSurfacePresentModesKHR(count)") || modeCount == 0) return false;
    std::vector<VkPresentModeKHR> modes(modeCount);
    res = vkGetPhysicalDeviceSurfacePresentModesKHR(r.physicalDevice, r.surface, &modeCount, modes.data());
    if (!vkOk(res, "vkGetPhysicalDeviceSurfacePresentModesKHR(list)")) return false;
    VkPresentModeKHR presentMode = choosePresentMode(modes);

    VkExtent2D extent = caps.currentExtent;
    if (extent.width == 0xFFFFFFFFu || extent.height == 0xFFFFFFFFu) {
        uint32_t w = std::max(1u, g_windowWidth.load());
        uint32_t h = std::max(1u, g_windowHeight.load());
        extent.width = std::clamp(w, caps.minImageExtent.width, caps.maxImageExtent.width);
        extent.height = std::clamp(h, caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    if (extent.width == 0 || extent.height == 0) {
        LOGE("Invalid swapchain extent %ux%u", extent.width, extent.height);
        return false;
    }
    r.extent = extent;

    uint32_t imageCount = caps.minImageCount + 1;
    if (caps.maxImageCount > 0 && imageCount > caps.maxImageCount) {
        imageCount = caps.maxImageCount;
    }

    VkSwapchainCreateInfoKHR ci{};
    ci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    ci.surface = r.surface;
    ci.minImageCount = imageCount;
    ci.imageFormat = r.format;
    ci.imageColorSpace = formats[0].colorSpace;
    for (const auto& f : formats) {
        if (f.format == r.format) {
            ci.imageColorSpace = f.colorSpace;
            break;
        }
    }
    ci.imageExtent = extent;
    ci.imageArrayLayers = 1;
    ci.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    // Render in the app's logical orientation; let the WSI rotate the
    // swapchain image to the panel instead of pre-rotating content.
    ci.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    if ((caps.supportedTransforms & ci.preTransform) == 0) {
        ci.preTransform = caps.currentTransform;
    }
    LOGI("Surface transform: current=%d supported=0x%x preTransform=%d",
         static_cast<int>(caps.currentTransform),
         static_cast<unsigned>(caps.supportedTransforms),
         static_cast<int>(ci.preTransform));
    ci.compositeAlpha = chooseCompositeAlpha(caps.supportedCompositeAlpha);
    ci.presentMode = presentMode;
    ci.clipped = VK_TRUE;
    ci.oldSwapchain = VK_NULL_HANDLE;
    res = vkCreateSwapchainKHR(r.device, &ci, nullptr, &r.swapchain);
    if (!vkOk(res, "vkCreateSwapchainKHR")) return false;

    uint32_t imageCountActual = 0;
    res = vkGetSwapchainImagesKHR(r.device, r.swapchain, &imageCountActual, nullptr);
    if (!vkOk(res, "vkGetSwapchainImagesKHR(count)")) return false;
    std::vector<VkImage> images(imageCountActual);
    res = vkGetSwapchainImagesKHR(r.device, r.swapchain, &imageCountActual, images.data());
    if (!vkOk(res, "vkGetSwapchainImagesKHR(list)")) return false;

    r.swapImages = images;
    if (!createSceneTargets(r)) return false;

    LOGI("Swapchain created: %ux%u format=%s (%d) images=%zu presentMode=%d",
         extent.width, extent.height, formatName(r.format), static_cast<int>(r.format),
         images.size(), static_cast<int>(presentMode));
    return true;
}

bool createGraphicsPipeline(Renderer& r);

bool recreateSwapchain(Renderer& r) {
    vkDeviceWaitIdle(r.device);
    destroySwapchainResources(r);
    if (!createSwapchain(r)) return false;
    return createGraphicsPipeline(r);
}

bool recreateSceneTargets(Renderer& r) {
    vkDeviceWaitIdle(r.device);
    destroySceneResources(r);
    if (!createSceneTargets(r)) return false;
    return createGraphicsPipeline(r);
}

bool createCommandsAndSync(Renderer& r) {
    VkCommandPoolCreateInfo poolCi{};
    poolCi.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolCi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolCi.queueFamilyIndex = r.queueFamily;
    VkResult res = vkCreateCommandPool(r.device, &poolCi, nullptr, &r.commandPool);
    if (!vkOk(res, "vkCreateCommandPool")) return false;

    VkCommandBufferAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    alloc.commandPool = r.commandPool;
    alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    alloc.commandBufferCount = 1;
    res = vkAllocateCommandBuffers(r.device, &alloc, &r.commandBuffer);
    if (!vkOk(res, "vkAllocateCommandBuffers")) return false;

    VkSemaphoreCreateInfo semCi{};
    semCi.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    res = vkCreateSemaphore(r.device, &semCi, nullptr, &r.imageAvailable);
    if (!vkOk(res, "vkCreateSemaphore(imageAvailable)")) return false;
    res = vkCreateSemaphore(r.device, &semCi, nullptr, &r.renderFinished);
    if (!vkOk(res, "vkCreateSemaphore(renderFinished)")) return false;

    VkFenceCreateInfo fenceCi{};
    fenceCi.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    res = vkCreateFence(r.device, &fenceCi, nullptr, &r.inFlight);
    return vkOk(res, "vkCreateFence");
}

struct PushConstants {
    float mvp[16];
    float color[4];
    float n0[4];
    float n1[4];
    float n2[4];
};

std::string lowerAscii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

fldata::resource::NameResolver g_nameResolver;
std::unordered_map<std::string, int> g_nickNameIds;
std::unordered_map<std::string, int> g_solarNameIds;
std::mutex g_namesMutex;

void rememberNickLocked(const std::string& nick, int ids) {
    if (!nick.empty() && ids > 0) g_nickNameIds[lowerAscii(nick)] = ids;
}

// Loads DLL string tables once per imported game root. Never executes DLL code.
void initResourceNames(fldata::Vfs& vfs) {
    const auto namesStart = std::chrono::steady_clock::now();
    fldata::resource::NameResolver loaded;
    std::string err;
    bool ok = fldata::resource::loadNameResolver(vfs, loaded, &err);
    if (!ok) LOGE("names: %s (nickname fallback active)", err.c_str());
    int sysTotal = 0, sysResolved = 0, baseTotal = 0, baseResolved = 0;
    std::unordered_map<std::string, int> nicks;
    std::string bytes;
    if (vfs.readFile("DATA/UNIVERSE/universe.ini", bytes)) {
        fldata::IniDocument doc = fldata::IniDocument::parse(bytes);
        for (const auto& sec : doc.sections()) {
            std::string sn = lowerAscii(sec.name);
            if (sn != "system" && sn != "base") continue;
            std::string nick;
            long long ids = 0;
            for (const auto& e : sec.entries) {
                std::string k = lowerAscii(e.key);
                if (k == "nickname") nick = e.value;
                else if (k == "strid_name") ids = std::strtoll(e.value.c_str(), nullptr, 10);
            }
            if (nick.empty()) continue;
            bool resolved = ids > 0 && loaded.names.find(static_cast<int>(ids)) != loaded.names.end();
            if (sn == "system") {
                ++sysTotal;
                if (resolved) ++sysResolved;
            } else {
                ++baseTotal;
                if (resolved) ++baseResolved;
            }
            if (ids > 0) nicks[lowerAscii(nick)] = static_cast<int>(ids);
        }
    }
    for (const auto& f : g_factions.factions) {
        if (f.idsName > 0) nicks[lowerAscii(f.nickname)] = f.idsName;
    }
    // KillableSolar.string_id indexes OfferBribeResources (DLL #5) at 329680+slot.
    std::unordered_map<std::string, int> solarNicks;
    std::string killBytes;
    if (vfs.readFile("DATA/RANDOMMISSIONS/killablesolars.ini", killBytes)) {
        for (const auto& ks : fldata::mission::parseKillableSolars(killBytes)) {
            if (!ks.nickname.empty() && ks.stringId > 0)
                solarNicks[lowerAscii(ks.nickname)] = 329680 + ks.stringId;
        }
    }
    {
        std::lock_guard<std::mutex> lock(g_namesMutex);
        g_nameResolver = std::move(loaded);
        g_nickNameIds = std::move(nicks);
        g_solarNameIds = std::move(solarNicks);
    }
    long long loadMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                           std::chrono::steady_clock::now() - namesStart)
                           .count();
    LOGI("names: libraries=%zu names=%zu infocards=%zu warnings=%zu load_ms=%lld | systems %d/%d bases %d/%d",
         g_nameResolver.libraries.size(), g_nameResolver.names.size(),
         g_nameResolver.infocards.size(), g_nameResolver.warnings.size(), loadMs,
         sysResolved, sysTotal, baseResolved, baseTotal);
}

std::string resolveResourceName(int ids, const std::string& fallback) {
    if (ids <= 0) return fallback;
    std::lock_guard<std::mutex> lock(g_namesMutex);
    auto it = g_nameResolver.names.find(ids);
    if (it != g_nameResolver.names.end()) return it->second;
    return fallback.empty() ? std::to_string(ids) : fallback;
}

std::string resolveNickname(const std::string& nickname) {
    std::lock_guard<std::mutex> lock(g_namesMutex);
    auto it = g_nickNameIds.find(lowerAscii(nickname));
    if (it == g_nickNameIds.end()) return nickname;
    return g_nameResolver.resolveName(it->second, nickname);
}

std::string campaignLineFor(const std::string& mission, int stage) {
    if (mission != "M01A" || stage < 0 || stage > 4) return "";
    if (stage >= 4) return "CAMPAIGN M01A: opening complete";
    const auto& obj = fldata::campaign::openingObjective(static_cast<unsigned>(stage));
    return "CAMPAIGN M01A [" + std::to_string(stage + 1) + "/4]: " +
           resolveResourceName(obj.textId, obj.fallback) +
           " (at a docked base)";
}

std::string sanitizeMapField(std::string text) {
    for (char& c : text) {
        if (c == '|' || c == '\n' || c == '\r') c = ' ';
    }
    return text;
}

void buildUniverseMapSnapshot(fldata::Vfs& vfs) {
    fldata::UniverseGraph graph;
    std::string err;
    if (!fldata::loadUniverse(vfs, graph, &err)) {
        LOGE("map: universe unavailable (%s)", err.c_str());
        return;
    }
    std::string out;
    for (const auto& sys : graph.systems) {
        if (!sys.hasPos) continue;
        out += "S|" + sanitizeMapField(sys.nickname) + "|" +
               sanitizeMapField(resolveNickname(sys.nickname)) + "|" +
               std::to_string(sys.posX) + "|" + std::to_string(sys.posY) + "\n";
    }
    for (const auto& edge : graph.edges) {
        out += "E|" + sanitizeMapField(edge.from) + "|" + sanitizeMapField(edge.to) + "\n";
    }
    std::lock_guard<std::mutex> lock(g_mapMutex);
    g_mapUniverseSnapshot = std::move(out);
}

std::string buildSystemMapSnapshot(const Renderer& r, const std::string& activeSystemNick) {
    float fwd[3] = {0, 0, -1};
    float px = 0.0f, pz = 0.0f;
    {
        std::lock_guard<std::mutex> lock(g_flightMutex);
        fldata::flight::forward(g_flight, fwd);
        px = g_flight.pos[0];
        pz = g_flight.pos[2];
    }
    std::string out = "S|" + sanitizeMapField(activeSystemNick) + "|" +
                      sanitizeMapField(resolveNickname(activeSystemNick)) + "|";
    out += std::to_string(px) + "|" + std::to_string(pz) + "|";
    out += std::to_string(fwd[0]) + "|" + std::to_string(fwd[2]) + "\n";
    for (size_t i = 0; i < r.systemObjects.size(); ++i) {
        const auto& o = r.systemObjects[i];
        if (o.isTradelaneRing) continue;
        const char* type = "other";
        if (o.isJumpGate) type = "jump_gate";
        else if (o.isJumpHole) type = "jump_hole";
        else if (o.isTradelaneRing) type = "tradelane";
        else if (o.archetypeType == "PLANET") type = "planet";
        else if (o.archetypeType == "STATION" || o.dockable) type = "station";
        else if (o.archetypeType == "SUN") type = "star";
        std::string name = resolveResourceName(o.idsName, resolveNickname(o.nickname));
        out += "O|" + std::to_string(i) + "|" + type + "|" +
               std::to_string(o.pos[0]) + "|" + std::to_string(o.pos[2]) + "|" +
               sanitizeMapField(name) + "\n";
    }
    return out;
}

std::string resolveCommodityDisplay(int idsName, const std::string& nickname) {
    if (idsName > 0) return resolveResourceName(idsName, nickname);
    std::lock_guard<std::mutex> lock(g_namesMutex);
    std::string resolved = fldata::resource::resolveCommodityName(g_nameResolver, nickname);
    if (!resolved.empty()) return resolved;
    return nickname.empty() ? std::to_string(idsName) : nickname;
}

// Replaces known nickname tokens (systems/bases/objects) with localized names.
std::string localizeNicknames(const std::string& text) {
    std::lock_guard<std::mutex> lock(g_namesMutex);
    if (g_nickNameIds.empty() && g_solarNameIds.empty()) return text;
    std::string out;
    out.reserve(text.size());
    size_t i = 0;
    while (i < text.size()) {
        unsigned char c = static_cast<unsigned char>(text[i]);
        if ((c == 'r' || c == 'R') && i + 2 < text.size() &&
            (text[i + 1] == 'm' || text[i + 1] == 'M') && text[i + 2] == '_' &&
            (i == 0 || (!std::isalnum(static_cast<unsigned char>(text[i - 1])) &&
                        text[i - 1] != '_'))) {
            size_t end = i + 3;
            while (end < text.size() &&
                   (std::isalnum(static_cast<unsigned char>(text[end])) ||
                    text[end] == '_' || text[end] == '-'))
                ++end;
            std::string tok = text.substr(i, end - i);
            auto it = g_solarNameIds.find(lowerAscii(tok));
            if (it != g_solarNameIds.end()) {
                std::string name = g_nameResolver.resolveName(it->second, tok);
                out += name.empty() ? tok : name;
                i = end;
                continue;
            }
        }
        if (std::isalnum(c) || c == '_') {
            size_t start = i;
            while (i < text.size()) {
                unsigned char d = static_cast<unsigned char>(text[i]);
                if (!std::isalnum(d) && d != '_') break;
                ++i;
            }
            std::string token = text.substr(start, i - start);
            auto it = g_nickNameIds.find(lowerAscii(token));
            if (it != g_nickNameIds.end()) {
                std::string name = g_nameResolver.resolveName(it->second, token);
                out += name.empty() ? token : name;
            } else {
                out += token;
            }
        } else {
            out.push_back(text[i]);
            ++i;
        }
    }
    return out;
}

void decodeDxtColor(uint16_t c, uint8_t out[3]) {
    int r = (c >> 11) & 31;
    int g = (c >> 5) & 63;
    int b = c & 31;
    out[0] = static_cast<uint8_t>((r << 3) | (r >> 2));
    out[1] = static_cast<uint8_t>((g << 2) | (g >> 4));
    out[2] = static_cast<uint8_t>((b << 3) | (b >> 2));
}

void decodeColorBlock(const uint8_t* p, bool dxt1, uint8_t block[4][4][4]) {
    uint16_t c0 = static_cast<uint16_t>(p[0] | (p[1] << 8));
    uint16_t c1 = static_cast<uint16_t>(p[2] | (p[3] << 8));
    uint8_t colors[4][4] = {};
    decodeDxtColor(c0, colors[0]);
    decodeDxtColor(c1, colors[1]);
    colors[0][3] = colors[1][3] = 255;
    if (!dxt1 || c0 > c1) {
        for (int i = 0; i < 3; ++i) {
            colors[2][i] = static_cast<uint8_t>((2 * colors[0][i] + colors[1][i]) / 3);
            colors[3][i] = static_cast<uint8_t>((colors[0][i] + 2 * colors[1][i]) / 3);
        }
        colors[2][3] = colors[3][3] = 255;
    } else {
        for (int i = 0; i < 3; ++i) colors[2][i] = static_cast<uint8_t>((colors[0][i] + colors[1][i]) / 2);
        colors[2][3] = 255;
        colors[3][3] = 0;
    }
    uint32_t bits = static_cast<uint32_t>(p[4]) | (static_cast<uint32_t>(p[5]) << 8) |
                    (static_cast<uint32_t>(p[6]) << 16) | (static_cast<uint32_t>(p[7]) << 24);
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            int idx = (bits >> (2 * (y * 4 + x))) & 3;
            for (int i = 0; i < 4; ++i) block[y][x][i] = colors[idx][i];
        }
    }
}

bool decodeTextureToRgba(const fldata::Texture& tex, std::vector<uint8_t>& rgba, uint32_t& w, uint32_t& h) {
    if (tex.surfaces.empty() || tex.surfaces[0].mips.empty()) return false;
    const fldata::TextureMip& mip = tex.surfaces[0].mips[0];
    w = mip.width;
    h = mip.height;
    if (w == 0 || h == 0) return false;
    rgba.assign(static_cast<size_t>(w) * h * 4, 255);
    if (tex.format == fldata::TextureFormat::Rgb24_888) {
        if (mip.pixels.size() < static_cast<size_t>(w) * h * 3) return false;
        for (size_t i = 0; i < static_cast<size_t>(w) * h; ++i) {
            rgba[i * 4 + 0] = mip.pixels[i * 3 + 0];
            rgba[i * 4 + 1] = mip.pixels[i * 3 + 1];
            rgba[i * 4 + 2] = mip.pixels[i * 3 + 2];
        }
        return true;
    }
    if (tex.format == fldata::TextureFormat::Rgba32_8888) {
        if (mip.pixels.size() < static_cast<size_t>(w) * h * 4) return false;
        rgba = mip.pixels;
        return true;
    }
    if (tex.format != fldata::TextureFormat::Dxt1 && tex.format != fldata::TextureFormat::Dxt3 &&
        tex.format != fldata::TextureFormat::Dxt5) return false;
    const size_t blockBytes = tex.format == fldata::TextureFormat::Dxt1 ? 8 : 16;
    const size_t bw = (w + 3) / 4, bh = (h + 3) / 4;
    if (mip.pixels.size() < bw * bh * blockBytes) return false;
    const uint8_t* src = mip.pixels.data();
    for (uint32_t by = 0; by < bh; ++by) {
        for (uint32_t bx = 0; bx < bw; ++bx) {
            const uint8_t* bp = src + (by * bw + bx) * blockBytes;
            uint8_t block[4][4][4] = {};
            if (tex.format == fldata::TextureFormat::Dxt1) {
                decodeColorBlock(bp, true, block);
            } else {
                if (tex.format == fldata::TextureFormat::Dxt3) {
                    decodeColorBlock(bp + 8, false, block);
                    for (int y = 0; y < 4; ++y) {
                        uint16_t a = static_cast<uint16_t>(bp[y * 2] | (bp[y * 2 + 1] << 8));
                        for (int x = 0; x < 4; ++x) block[y][x][3] = static_cast<uint8_t>(((a >> (4 * x)) & 15) * 17);
                    }
                } else {
                    decodeColorBlock(bp + 8, false, block);
                    uint8_t al[8];
                    for (int i = 0; i < 8; ++i) al[i] = bp[i];
                    uint64_t bits = 0;
                    for (int i = 0; i < 6; ++i) bits |= static_cast<uint64_t>(bp[2 + i]) << (8 * i);
                    uint8_t table[8];
                    table[0] = al[0];
                    table[1] = al[1];
                    if (al[0] > al[1]) {
                        for (int i = 1; i < 7; ++i)
                            table[i + 1] = static_cast<uint8_t>(((7 - i) * al[0] + i * al[1]) / 7);
                    } else {
                        for (int i = 1; i < 5; ++i)
                            table[i + 1] = static_cast<uint8_t>(((5 - i) * al[0] + i * al[1]) / 5);
                        table[6] = 0;
                        table[7] = 255;
                    }
                    for (int y = 0; y < 4; ++y)
                        for (int x = 0; x < 4; ++x)
                            block[y][x][3] = table[(bits >> (3 * (y * 4 + x))) & 7];
                }
            }
            for (int y = 0; y < 4 && by * 4 + y < h; ++y) {
                for (int x = 0; x < 4 && bx * 4 + x < w; ++x) {
                    size_t di = ((by * 4 + y) * w + bx * 4 + x) * 4;
                    for (int i = 0; i < 4; ++i) rgba[di + i] = block[y][x][i];
                }
            }
        }
    }
    return true;
}

bool createDescriptorResources(Renderer& r) {
    VkDescriptorSetLayoutBinding binding{};
    binding.binding = 0;
    binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    binding.descriptorCount = 1;
    binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo dci{};
    dci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dci.bindingCount = 1;
    dci.pBindings = &binding;
    if (!vkOk(vkCreateDescriptorSetLayout(r.device, &dci, nullptr, &r.descriptorLayout),
              "vkCreateDescriptorSetLayout")) return false;

    VkPushConstantRange range{};
    range.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    range.offset = 0;
    range.size = sizeof(PushConstants);
    VkPipelineLayoutCreateInfo plci{};
    plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    plci.setLayoutCount = 1;
    plci.pSetLayouts = &r.descriptorLayout;
    plci.pushConstantRangeCount = 1;
    plci.pPushConstantRanges = &range;
    if (!vkOk(vkCreatePipelineLayout(r.device, &plci, nullptr, &r.pipelineLayout), "vkCreatePipelineLayout"))
        return false;

    VkDescriptorPoolSize size{};
    size.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    size.descriptorCount = 2048;
    VkDescriptorPoolCreateInfo pci{};
    pci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pci.maxSets = 2048;
    pci.poolSizeCount = 1;
    pci.pPoolSizes = &size;
    if (!vkOk(vkCreateDescriptorPool(r.device, &pci, nullptr, &r.descriptorPool), "vkCreateDescriptorPool"))
        return false;

    VkSamplerCreateInfo sci{};
    sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sci.magFilter = VK_FILTER_LINEAR;
    sci.minFilter = VK_FILTER_LINEAR;
    sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sci.maxLod = 0.0f;
    return vkOk(vkCreateSampler(r.device, &sci, nullptr, &r.sampler), "vkCreateSampler");
}

VkShaderModule createShaderModule(Renderer& r, const uint32_t* code, size_t bytes) {
    VkShaderModuleCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    ci.codeSize = bytes;
    ci.pCode = code;
    VkShaderModule mod = VK_NULL_HANDLE;
    if (!vkOk(vkCreateShaderModule(r.device, &ci, nullptr, &mod), "vkCreateShaderModule")) return VK_NULL_HANDLE;
    return mod;
}

bool createGraphicsPipeline(Renderer& r) {
    VkShaderModule vs = createShaderModule(r, kShipVertSpv, sizeof(kShipVertSpv));
    VkShaderModule fs = createShaderModule(r, kShipFragSpv, sizeof(kShipFragSpv));
    if (!vs || !fs) {
        if (vs) vkDestroyShaderModule(r.device, vs, nullptr);
        if (fs) vkDestroyShaderModule(r.device, fs, nullptr);
        return false;
    }
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vs;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fs;
    stages[1].pName = "main";

    VkVertexInputBindingDescription bind{};
    bind.binding = 0;
    bind.stride = sizeof(Vertex);
    bind.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    VkVertexInputAttributeDescription attrs[3]{};
    attrs[0].location = 0;
    attrs[0].binding = 0;
    attrs[0].format = VK_FORMAT_R32G32B32_SFLOAT;
    attrs[0].offset = offsetof(Vertex, pos);
    attrs[1].location = 1;
    attrs[1].binding = 0;
    attrs[1].format = VK_FORMAT_R32G32B32_SFLOAT;
    attrs[1].offset = offsetof(Vertex, normal);
    attrs[2].location = 2;
    attrs[2].binding = 0;
    attrs[2].format = VK_FORMAT_R32G32_SFLOAT;
    attrs[2].offset = offsetof(Vertex, uv);
    VkPipelineVertexInputStateCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &bind;
    vi.vertexAttributeDescriptionCount = 3;
    vi.pVertexAttributeDescriptions = attrs;

    VkPipelineInputAssemblyStateCreateInfo ia{};
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo vp{};
    vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vp.viewportCount = 1;
    vp.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rs{};
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_BACK_BIT;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms{};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = r.sceneSamples;

    VkPipelineDepthStencilStateCreateInfo ds{};
    ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    ds.depthTestEnable = VK_TRUE;
    ds.depthWriteEnable = VK_TRUE;
    ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

    VkPipelineColorBlendAttachmentState cbAtt{};
    cbAtt.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                           VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cb{};
    cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount = 1;
    cb.pAttachments = &cbAtt;

    VkDynamicState dynStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{};
    dyn.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dyn.dynamicStateCount = 2;
    dyn.pDynamicStates = dynStates;

    VkGraphicsPipelineCreateInfo pci{};
    pci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pci.stageCount = 2;
    pci.pStages = stages;
    pci.pVertexInputState = &vi;
    pci.pInputAssemblyState = &ia;
    pci.pViewportState = &vp;
    pci.pRasterizationState = &rs;
    pci.pMultisampleState = &ms;
    pci.pDepthStencilState = &ds;
    pci.pColorBlendState = &cb;
    pci.pDynamicState = &dyn;
    pci.layout = r.pipelineLayout;
    pci.renderPass = r.renderPass;
    pci.subpass = 0;
    VkResult res = vkCreateGraphicsPipelines(r.device, VK_NULL_HANDLE, 1, &pci, nullptr, &r.pipeline);
    vkDestroyShaderModule(r.device, vs, nullptr);
    vkDestroyShaderModule(r.device, fs, nullptr);
    return vkOk(res, "vkCreateGraphicsPipelines");
}

bool uploadTexture(Renderer& r, const fldata::Texture& tex, GpuTexture& out) {
    std::vector<uint8_t> rgba;
    uint32_t w = 0, h = 0;
    if (!decodeTextureToRgba(tex, rgba, w, h)) {
        LOGE("Texture decode failed: %s format=%d", tex.name.c_str(), static_cast<int>(tex.format));
        return false;
    }
    out.bytes = rgba.size();
    VkBuffer staging = VK_NULL_HANDLE;
    VkDeviceMemory stagingMem = VK_NULL_HANDLE;
    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = rgba.size();
    bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (!vkOk(vkCreateBuffer(r.device, &bci, nullptr, &staging), "vkCreateBuffer(tex staging)")) return false;
    VkMemoryRequirements breq{};
    vkGetBufferMemoryRequirements(r.device, staging, &breq);
    VkMemoryAllocateInfo bai{};
    bai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    bai.allocationSize = breq.size;
    bai.memoryTypeIndex = findMemoryType(r, breq.memoryTypeBits,
                                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (bai.memoryTypeIndex == UINT32_MAX ||
        !vkOk(vkAllocateMemory(r.device, &bai, nullptr, &stagingMem), "vkAllocateMemory(tex staging)")) return false;
    if (!vkOk(vkBindBufferMemory(r.device, staging, stagingMem, 0), "vkBindBufferMemory(tex staging)")) return false;
    void* mapped = nullptr;
    if (!vkOk(vkMapMemory(r.device, stagingMem, 0, rgba.size(), 0, &mapped), "vkMapMemory(tex staging)")) return false;
    std::memcpy(mapped, rgba.data(), rgba.size());
    vkUnmapMemory(r.device, stagingMem);

    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = VK_FORMAT_R8G8B8A8_UNORM;
    ii.extent = {w, h, 1};
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (!vkOk(vkCreateImage(r.device, &ii, nullptr, &out.image), "vkCreateImage(texture)")) return false;
    VkMemoryRequirements ireq{};
    vkGetImageMemoryRequirements(r.device, out.image, &ireq);
    VkMemoryAllocateInfo iai{};
    iai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    iai.allocationSize = ireq.size;
    iai.memoryTypeIndex = findMemoryType(r, ireq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (iai.memoryTypeIndex == UINT32_MAX ||
        !vkOk(vkAllocateMemory(r.device, &iai, nullptr, &out.memory), "vkAllocateMemory(texture)")) return false;
    if (!vkOk(vkBindImageMemory(r.device, out.image, out.memory, 0), "vkBindImageMemory(texture)")) return false;

    VkCommandBuffer cb = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo cai{};
    cai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cai.commandPool = r.commandPool;
    cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cai.commandBufferCount = 1;
    vkAllocateCommandBuffers(r.device, &cai, &cb);
    VkCommandBufferBeginInfo cbi{};
    cbi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    cbi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cb, &cbi);
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = out.image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.layerCount = 1;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                         0, nullptr, 0, nullptr, 1, &barrier);
    VkBufferImageCopy region{};
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.layerCount = 1;
    region.imageExtent = {w, h, 1};
    vkCmdCopyBufferToImage(cb, staging, out.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0,
                         0, nullptr, 0, nullptr, 1, &barrier);
    vkEndCommandBuffer(cb);
    VkSubmitInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cb;
    vkQueueSubmit(r.queue, 1, &si, VK_NULL_HANDLE);
    vkQueueWaitIdle(r.queue);
    vkFreeCommandBuffers(r.device, r.commandPool, 1, &cb);
    vkDestroyBuffer(r.device, staging, nullptr);
    vkFreeMemory(r.device, stagingMem, nullptr);

    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = out.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = VK_FORMAT_R8G8B8A8_UNORM;
    vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vi.subresourceRange.levelCount = 1;
    vi.subresourceRange.layerCount = 1;
    if (!vkOk(vkCreateImageView(r.device, &vi, nullptr, &out.view), "vkCreateImageView(texture)")) return false;

    VkDescriptorSetAllocateInfo dai{};
    dai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    dai.descriptorPool = r.descriptorPool;
    dai.descriptorSetCount = 1;
    dai.pSetLayouts = &r.descriptorLayout;
    if (!vkOk(vkAllocateDescriptorSets(r.device, &dai, &out.descriptor), "vkAllocateDescriptorSets(texture)")) return false;
    VkDescriptorImageInfo dii{};
    dii.sampler = r.sampler;
    dii.imageView = out.view;
    dii.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = out.descriptor;
    write.dstBinding = 0;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &dii;
    vkUpdateDescriptorSets(r.device, 1, &write, 0, nullptr);
    return true;
}

bool createHostBuffer(Renderer& r, VkBuffer& buf, VkDeviceMemory& mem, const void* data, size_t bytes,
                      VkBufferUsageFlags usage) {
    VkBufferCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    ci.size = bytes;
    ci.usage = usage;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (!vkOk(vkCreateBuffer(r.device, &ci, nullptr, &buf), "vkCreateBuffer(mesh)")) return false;
    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(r.device, buf, &req);
    VkMemoryAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = findMemoryType(r, req.memoryTypeBits,
                                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (ai.memoryTypeIndex == UINT32_MAX ||
        !vkOk(vkAllocateMemory(r.device, &ai, nullptr, &mem), "vkAllocateMemory(mesh)")) return false;
    if (!vkOk(vkBindBufferMemory(r.device, buf, mem, 0), "vkBindBufferMemory(mesh)")) return false;
    void* mapped = nullptr;
    if (!vkOk(vkMapMemory(r.device, mem, 0, bytes, 0, &mapped), "vkMapMemory(mesh)")) return false;
    std::memcpy(mapped, data, bytes);
    vkUnmapMemory(r.device, mem);
    return true;
}

struct AssetStore {
    struct Lib {
        bool ok = false;
        fldata::MaterialLibrary mats;
        fldata::TextureLibrary texs;
        std::unordered_map<uint32_t, size_t> matById;
        std::unordered_map<std::string, size_t> matByName;
        std::unordered_map<std::string, size_t> texByName;
    };
    Renderer& r;
    fldata::Vfs& vfs;
    std::unordered_map<std::string, Lib> libs;
    std::unordered_map<std::string, size_t> uploadedTex;
    std::unordered_map<std::string, size_t> matSlots;
    bool ok = true;

    AssetStore(Renderer& rr, fldata::Vfs& vv) : r(rr), vfs(vv) {
        fldata::Texture white;
        white.name = "__white";
        white.format = fldata::TextureFormat::Rgba32_8888;
        white.width = white.height = 1;
        fldata::TextureMip wm;
        wm.width = wm.height = 1;
        wm.pixels = {255, 255, 255, 255};
        fldata::TextureSurface ws;
        ws.mips.push_back(wm);
        white.surfaces.push_back(ws);
        GpuTexture gpu;
        if (!uploadTexture(r, white, gpu)) {
            ok = false;
            return;
        }
        r.textures.push_back(gpu);
        r.textureBytes += gpu.bytes;
    }

    Lib* lib(const std::string& path) {
        std::string key = lowerAscii(path);
        auto it = libs.find(key);
        if (it != libs.end()) return &it->second;
        Lib l;
        std::string bytes, err;
        if (!vfs.readFile(path, bytes, &err)) {
            LOGE("Material library missing: %s (%s)", path.c_str(), err.c_str());
            return &libs.emplace(key, std::move(l)).first->second;
        }
        try {
            fldata::UtfDocument doc = fldata::UtfDocument::parse(bytes);
            const fldata::UtfNode* mn = fldata::findMaterialLibrary(doc);
            const fldata::UtfNode* tn = fldata::findTextureLibrary(doc);
            if (mn) l.mats = fldata::parseMaterialLibrary(doc, *mn);
            if (tn) l.texs = fldata::parseTextureLibrary(doc, *tn);
            l.ok = mn || tn;
            for (size_t i = 0; i < l.mats.materials.size(); ++i) {
                const auto& m = l.mats.materials[i];
                l.matByName[lowerAscii(m.name)] = i;
                l.matById[fldata::resourceId(m.name)] = i;
            }
            for (size_t i = 0; i < l.texs.textures.size(); ++i) {
                l.texByName[lowerAscii(l.texs.textures[i].name)] = i;
            }
        } catch (const std::exception& e) {
            LOGE("Material library parse failed: %s (%s)", path.c_str(), e.what());
        }
        return &libs.emplace(key, std::move(l)).first->second;
    }

    size_t textureByName(const std::vector<std::string>& paths, const std::string& name) {
        std::string lname = lowerAscii(name);
        for (const auto& path : paths) {
            std::string key = lowerAscii(path);
            Lib* l = lib(path);
            if (!l->ok) continue;
            auto it = l->texByName.find(lname);
            if (it == l->texByName.end()) continue;
            std::string ukey = key + "|" + lname;
            auto uit = uploadedTex.find(ukey);
            if (uit != uploadedTex.end()) return uit->second;
            GpuTexture gpu;
            if (!uploadTexture(r, l->texs.textures[it->second], gpu)) {
                LOGE("Texture upload failed: %s", name.c_str());
                return 0;
            }
            size_t slot = r.textures.size();
            r.textures.push_back(gpu);
            r.textureBytes += gpu.bytes;
            uploadedTex[ukey] = slot;
            return slot;
        }
        LOGE("Texture not found in libraries: %s", name.c_str());
        return 0;
    }

    size_t materialSlot(const std::vector<std::string>& paths, uint32_t materialId,
                        const std::string& materialName) {
        std::string lname = lowerAscii(materialName);
        for (const auto& path : paths) {
            std::string key = lowerAscii(path);
            Lib* l = lib(path);
            if (!l->ok) continue;
            size_t idx = SIZE_MAX;
            if (materialId != 0) {
                auto it = l->matById.find(materialId);
                if (it != l->matById.end()) idx = it->second;
            }
            if (idx == SIZE_MAX && !lname.empty()) {
                auto it = l->matByName.find(lname);
                if (it != l->matByName.end()) idx = it->second;
            }
            if (idx == SIZE_MAX) continue;
            std::string mkey = key + "|" + std::to_string(idx);
            auto sit = matSlots.find(mkey);
            if (sit != matSlots.end()) return sit->second;
            const fldata::Material& m = l->mats.materials[idx];
            GpuMaterial gm;
            if (m.hasDiffuse) {
                gm.color[0] = m.diffuse.r;
                gm.color[1] = m.diffuse.g;
                gm.color[2] = m.diffuse.b;
                gm.color[3] = 1.0f;
            }
            if (!m.diffuseTexture.name.empty())
                gm.texture = static_cast<uint32_t>(textureByName(paths, m.diffuseTexture.name));
            size_t slot = r.materials.size();
            r.materials.push_back(gm);
            matSlots[mkey] = slot;
            return slot;
        }
        LOGE("Material unresolved: %s id=%u", materialName.c_str(), materialId);
        // Fallback white material slot keyed separately.
        auto fit = matSlots.find("__fallback");
        if (fit != matSlots.end()) return fit->second;
        GpuMaterial gm;
        size_t slot = r.materials.size();
        r.materials.push_back(gm);
        matSlots["__fallback"] = slot;
        return slot;
    }
};

struct ModelStats {
    size_t parts = 0;
    size_t joints = 0;
    size_t resolvedJoints = 0;
    uint32_t tris = 0;
    float center[3] = {0.0f, 0.0f, 0.0f};
    float radius = 1.0f;
    fldata::TextureFormat fmt = fldata::TextureFormat::Dxt1;
};

bool appendSphereModel(AssetStore& assets, fldata::Vfs& vfs, const std::string& modelPath,
                       const std::vector<std::string>& materialPaths, int objectId,
                       std::vector<Vertex>& allVertices, std::vector<uint32_t>& allIndices,
                       ModelStats& stats, std::vector<DrawCmd>& outDraws) {
    std::string bytes, err;
    if (!vfs.readFile(modelPath, bytes, &err)) {
        LOGE("Sphere model missing: %s (%s)", modelPath.c_str(), err.c_str());
        return false;
    }
    try {
        fldata::UtfDocument doc = fldata::UtfDocument::parse(bytes);
        const fldata::UtfNode* root = &doc.root();
        if (const fldata::UtfNode* sp = root->findChild("Sphere")) root = sp;
        const fldata::UtfNode* rn = root->findChild("Radius");
        const fldata::UtfNode* sn = root->findChild("Sides");
        if (!rn || !sn) return false;
        float radius = 0.0f;
        uint32_t sides = 0;
        auto rd = doc.leafData(*rn);
        auto sd = doc.leafData(*sn);
        if (rd.size() >= 4) std::memcpy(&radius, rd.data(), 4);
        if (sd.size() >= 4) std::memcpy(&sides, sd.data(), 4);
        if (!(radius > 0.0f)) return false;
        (void)sides;
        std::vector<std::string> matNames;
        for (int i = 0; i < 64; ++i) {
            const fldata::UtfNode* mn = root->findChild("M" + std::to_string(i));
            if (!mn) break;
            auto md = doc.leafData(*mn);
            std::string n(md.data(), md.size());
            while (!n.empty() && (n.back() == '\0' || n.back() == ' ')) n.pop_back();
            matNames.push_back(n);
        }
        if (matNames.size() > 1 && lowerAscii(matNames.back()).find("atmosphere") != std::string::npos)
            matNames.pop_back();
        if (matNames.empty()) return false;
        const int lonSeg = 32;
        const int bands = static_cast<int>(matNames.size());
        for (int band = 0; band < bands; ++band) {
            uint32_t first = static_cast<uint32_t>(allIndices.size());
            float th0 = 3.14159265358979f * static_cast<float>(band) / bands;
            float th1 = 3.14159265358979f * static_cast<float>(band + 1) / bands;
            auto posAt = [&](float th, float ph, float out[3]) {
                out[0] = radius * std::sin(th) * std::cos(ph);
                out[1] = radius * std::cos(th);
                out[2] = radius * std::sin(th) * std::sin(ph);
            };
            for (int j = 0; j < lonSeg; ++j) {
                float ph0 = 6.28318530718f * static_cast<float>(j) / lonSeg;
                float ph1 = 6.28318530718f * static_cast<float>(j + 1) / lonSeg;
                float q[4][3];
                float uvs[3][2] = {
                    {static_cast<float>(j) / lonSeg, static_cast<float>(band) / bands},
                    {static_cast<float>(j + 1) / lonSeg, static_cast<float>(band) / bands},
                    {static_cast<float>(j + 1) / lonSeg, static_cast<float>(band + 1) / bands},
                };
                float uv4[2] = {static_cast<float>(j) / lonSeg, static_cast<float>(band + 1) / bands};
                posAt(th0, ph0, q[0]);
                posAt(th0, ph1, q[1]);
                posAt(th1, ph1, q[2]);
                posAt(th1, ph0, q[3]);
                // Two-sided faces (matches starfield approach); normals outward.
                uint32_t tris[2][3] = {{0, 1, 2}, {0, 2, 3}};
                for (int rev = 0; rev < 2; ++rev) {
                    for (int t = 0; t < 2; ++t) {
                        int order[3] = {static_cast<int>(tris[t][0]), static_cast<int>(tris[t][1]), static_cast<int>(tris[t][2])};
                        if (rev) std::swap(order[1], order[2]);
                        for (int k = 0; k < 3; ++k) {
                            int qi = order[k];
                            float p[3];
                            std::memcpy(p, q[qi], sizeof(p));
                            Vertex v{};
                            v.pos[0] = p[0]; v.pos[1] = p[1]; v.pos[2] = p[2];
                            float nl = std::sqrt(p[0]*p[0] + p[1]*p[1] + p[2]*p[2]);
                            v.normal[0] = p[0] / nl; v.normal[1] = p[1] / nl; v.normal[2] = p[2] / nl;
                            v.uv[0] = qi == 3 ? uv4[0] : uvs[qi][0];
                            v.uv[1] = qi == 3 ? uv4[1] : uvs[qi][1];
                            allVertices.push_back(v);
                            allIndices.push_back(static_cast<uint32_t>(allVertices.size() - 1));
                        }
                    }
                }
            }
            std::string mname = matNames[band];
            size_t matSlot = assets.materialSlot(materialPaths, fldata::resourceId(mname), mname);
            DrawCmd cmd{};
            cmd.firstIndex = first;
            cmd.indexCount = static_cast<uint32_t>(allIndices.size()) - first;
            cmd.material = static_cast<uint32_t>(matSlot);
            cmd.objectId = objectId;
            if (cmd.indexCount > 0) outDraws.push_back(cmd);
        }
        stats.center[0] = stats.center[1] = stats.center[2] = 0.0f;
        stats.radius = radius;
        uint32_t tris = 0;
        for (const auto& d : outDraws) tris += d.indexCount / 3;
        stats.tris = tris;
        LOGI("Appended sphere %s: radius=%.1f bands=%zu tris=%u", modelPath.c_str(), radius, matNames.size(), tris);
        return !outDraws.empty();
    } catch (const std::exception& e) {
        LOGE("Sphere parse failed %s: %s", modelPath.c_str(), e.what());
        return false;
    }
}

bool appendModel(Renderer& r, AssetStore& assets, fldata::Vfs& vfs, const std::string& modelPath,
                 const std::vector<std::string>& materialPaths, int objectId,
                 std::vector<Vertex>& allVertices, std::vector<uint32_t>& allIndices,
                 ModelStats& stats, std::vector<DrawCmd>& outDraws) {
    const size_t vertStart = allVertices.size();
    const size_t idxStart = allIndices.size();
    if (lowerAscii(modelPath).size() >= 4 &&
        lowerAscii(modelPath).substr(lowerAscii(modelPath).size() - 4) == ".sph") {
        return appendSphereModel(assets, vfs, modelPath, materialPaths, objectId,
                                 allVertices, allIndices, stats, outDraws);
    }
    std::string modelBytes, readError;
    if (!vfs.readFile(modelPath, modelBytes, &readError)) {
        std::string err = "Error: cannot open model " + modelPath + ": " + readError;
        LOGE("%s", err.c_str());
        return false;
    }

    try {
        fldata::UtfDocument modelDoc = fldata::UtfDocument::parse(modelBytes);
        fldata::Model model = fldata::parseModel(modelDoc);

        std::unordered_map<std::string, const fldata::Part*> partByObject;
        std::unordered_map<std::string, const fldata::Part*> partByFile;
        std::unordered_map<std::string, const fldata::Joint*> fixedJoint;
        if (model.compound) {
            for (const auto& p : model.compound->parts) {
                if (!p.objectName.empty()) partByObject[lowerAscii(p.objectName)] = &p;
                if (!p.fileName.empty()) partByFile[lowerAscii(p.fileName)] = &p;
            }
            for (const auto& j : model.compound->joints) {
                fixedJoint[lowerAscii(j.childName)] = &j;
            }
        }
        struct Xform {
            float m[9];
            float t[3];
        };
        auto identity = []() {
            Xform x{};
            x.m[0] = x.m[4] = x.m[8] = 1.0f;
            return x;
        };

        float bmin[3] = {1e30f, 1e30f, 1e30f};
        float bmax[3] = {-1e30f, -1e30f, -1e30f};
        size_t resolvedParts = 0;
        for (const auto& frag : model.fragments) {
            if (frag.part.levels.empty()) continue;
            const fldata::Part* part = nullptr;
            std::string fragKey = lowerAscii(frag.name);
            auto pfit = partByFile.find(fragKey);
            if (pfit != partByFile.end()) part = pfit->second;
            std::string objKey = part ? lowerAscii(part->objectName) : std::string();
            const fldata::Joint* joint = nullptr;
            if (!objKey.empty()) {
                auto jit = fixedJoint.find(objKey);
                if (jit != fixedJoint.end()) joint = jit->second;
            }
            Xform xf = identity();
            if (joint) {
                for (int i = 0; i < 9; ++i) xf.m[i] = joint->orientation[i];
                xf.t[0] = joint->position.x;
                xf.t[1] = joint->position.y;
                xf.t[2] = joint->position.z;
                ++resolvedParts;
            }
            const fldata::MeshRef& ref = frag.part.levels[0];
            const fldata::Mesh* mesh = nullptr;
            for (const auto& candidate : model.meshes) {
                if (fldata::resourceId(candidate.name) == ref.meshId) {
                    mesh = &candidate;
                    break;
                }
            }
            if (!mesh) {
                LOGE("Mesh not found for fragment %s meshId=%u", frag.name.c_str(), ref.meshId);
                continue;
            }
            for (const fldata::MeshDraw& draw : fldata::meshDraws(*mesh, ref)) {
                if (mesh->primitive != 4) {
                    LOGE("Unsupported primitive %u in %s", mesh->primitive, mesh->name.c_str());
                    continue;
                }
                uint32_t first = static_cast<uint32_t>(allIndices.size());
                for (uint16_t k = 0; k < draw.elementCount; ++k) {
                    if (draw.indexStart + k >= mesh->indices.size()) break;
                    uint32_t vi = draw.baseVertex + mesh->indices[draw.indexStart + k];
                    if (vi >= mesh->vertices.size()) continue;
                    const fldata::Vertex& src = mesh->vertices[vi];
                    float p[3] = {src.position.x, src.position.y, src.position.z};
                    float n[3] = {src.normal.x, src.normal.y, src.normal.z};
                    float tp[3] = {
                        xf.m[0] * p[0] + xf.m[1] * p[1] + xf.m[2] * p[2] + xf.t[0],
                        xf.m[3] * p[0] + xf.m[4] * p[1] + xf.m[5] * p[2] + xf.t[1],
                        xf.m[6] * p[0] + xf.m[7] * p[1] + xf.m[8] * p[2] + xf.t[2],
                    };
                    float tn[3] = {
                        xf.m[0] * n[0] + xf.m[1] * n[1] + xf.m[2] * n[2],
                        xf.m[3] * n[0] + xf.m[4] * n[1] + xf.m[5] * n[2],
                        xf.m[6] * n[0] + xf.m[7] * n[1] + xf.m[8] * n[2],
                    };
                    float nl = std::sqrt(tn[0] * tn[0] + tn[1] * tn[1] + tn[2] * tn[2]);
                    if (nl > 1e-6f) {
                        tn[0] /= nl;
                        tn[1] /= nl;
                        tn[2] /= nl;
                    }
                    Vertex v{};
                    v.pos[0] = tp[0]; v.pos[1] = tp[1]; v.pos[2] = tp[2];
                    v.normal[0] = tn[0]; v.normal[1] = tn[1]; v.normal[2] = tn[2];
                    v.uv[0] = src.uvCount > 0 ? src.uv[0].x : 0.0f;
                    v.uv[1] = src.uvCount > 0 ? src.uv[0].y : 0.0f;
                    allVertices.push_back(v);
                    allIndices.push_back(static_cast<uint32_t>(allVertices.size() - 1));
                    for (int a = 0; a < 3; ++a) {
                        bmin[a] = std::min(bmin[a], tp[a]);
                        bmax[a] = std::max(bmax[a], tp[a]);
                    }
                }
                size_t matSlot = assets.materialSlot(materialPaths, draw.materialId, draw.materialName);
                DrawCmd cmd{};
                cmd.firstIndex = first;
                cmd.indexCount = static_cast<uint32_t>(allIndices.size()) - first;
                cmd.material = static_cast<uint32_t>(matSlot);
                cmd.objectId = objectId;
                if (cmd.indexCount > 0) outDraws.push_back(cmd);
            }
        }
        if (allVertices.size() == vertStart || allIndices.size() == idxStart) {
            std::string err = "Error: model contained no drawable geometry";
            LOGE("%s", err.c_str());
            setSceneInfo(err);
            return false;
        }
        for (int a = 0; a < 3; ++a) stats.center[a] = (bmin[a] + bmax[a]) * 0.5f;
        float rad2 = 0.0f;
        for (size_t i = vertStart; i < allVertices.size(); ++i) {
            const Vertex& v = allVertices[i];
            float dx = v.pos[0] - stats.center[0], dy = v.pos[1] - stats.center[1], dz = v.pos[2] - stats.center[2];
            rad2 = std::max(rad2, dx * dx + dy * dy + dz * dz);
        }
        stats.radius = std::max(0.01f, std::sqrt(rad2));
        stats.parts = model.compound ? model.compound->parts.size() : 0;
        stats.joints = model.compound ? model.compound->joints.size() : 0;
        stats.resolvedJoints = resolvedParts;
        stats.tris = static_cast<uint32_t>((allIndices.size() - idxStart) / 3);
        LOGI("Appended model %s: tris=%u center=(%.1f,%.1f,%.1f) radius=%.1f",
             modelPath.c_str(), stats.tris, stats.center[0], stats.center[1], stats.center[2], stats.radius);
        return true;
    } catch (const std::exception& e) {
        std::string err = std::string("Error: parse failed: ") + e.what();
        LOGE("%s", err.c_str());
        setSceneInfo(err);
        return false;
    }
}

struct Rng {
    uint32_t s;
    float next() {
        s = s * 1664525u + 1013904223u;
        return static_cast<float>(s >> 8) / 16777216.0f;
    }
};

void appendStarfield(Renderer& r, std::vector<Vertex>& allVertices,
                     std::vector<uint32_t>& allIndices) {
    uint32_t starSlot;
    if (r.starMaterialSlot >= 0) {
        starSlot = static_cast<uint32_t>(r.starMaterialSlot);
    } else {
        GpuMaterial starMat{};
        starMat.color[0] = starMat.color[1] = starMat.color[2] = 3.0f;
        starMat.color[3] = 1.0f;
        starMat.texture = 0;
        starSlot = static_cast<uint32_t>(r.materials.size());
        r.starMaterialSlot = static_cast<int>(starSlot);
        r.materials.push_back(starMat);
    }
    Rng rng{0x51a7f11du};
    constexpr int kBuckets = 10;
    const int perBucket = kStarCount / kBuckets;
    for (int bucket = 0; bucket < kBuckets; ++bucket) {
      uint32_t first = static_cast<uint32_t>(allIndices.size());
      for (int i = 0; i < perBucket; ++i) {
        float z = rng.next() * 2.0f - 1.0f;
        float a = rng.next() * 6.2831853f;
        float xy = std::sqrt(std::max(0.0f, 1.0f - z * z));
        float d[3] = {xy * std::cos(a), xy * std::sin(a), z};
        float upRef[3] = {0.0f, 1.0f, 0.0f};
        if (std::fabs(d[1]) > 0.9f) { upRef[0] = 1.0f; upRef[1] = 0.0f; }
        float t[3] = {d[1] * upRef[2] - d[2] * upRef[1],
                      d[2] * upRef[0] - d[0] * upRef[2],
                      d[0] * upRef[1] - d[1] * upRef[0]};
        float tl = std::sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
        for (int k = 0; k < 3; ++k) t[k] /= tl;
        float b[3] = {d[1] * t[2] - d[2] * t[1],
                      d[2] * t[0] - d[0] * t[2],
                      d[0] * t[1] - d[1] * t[0]};
        float rad = 0.0009f + rng.next() * 0.0013f;
        float corners[3][3];
        for (int c = 0; c < 3; ++c) {
            float ang = c * 2.0943951f;
            float cu = std::cos(ang) * rad, cv = std::sin(ang) * rad;
            for (int k = 0; k < 3; ++k) corners[c][k] = d[k] + t[k] * cu + b[k] * cv;
        }
        auto pushVert = [&](int c) {
            Vertex v{};
            for (int k = 0; k < 3; ++k) { v.pos[k] = corners[c][k]; v.normal[k] = d[k]; }
            v.uv[0] = v.uv[1] = 0.5f;
            allVertices.push_back(v);
            allIndices.push_back(static_cast<uint32_t>(allVertices.size() - 1));
        };
        pushVert(0); pushVert(1); pushVert(2);
        pushVert(0); pushVert(2); pushVert(1);  // opposite winding survives either facing convention
      }
      DrawCmd cmd{};
      cmd.firstIndex = first;
      cmd.indexCount = static_cast<uint32_t>(allIndices.size()) - first;
      cmd.material = starSlot;
      cmd.objectId = 2;
      cmd.starBucket = bucket;
      r.draws.push_back(cmd);
    }
}

void appendProjectileMesh(Renderer& r, std::vector<Vertex>& allVertices,
                          std::vector<uint32_t>& allIndices) {
    if (r.projectileMatNpc < 0) {
        GpuMaterial red{};
        red.color[0] = 3.5f; red.color[1] = 0.35f; red.color[2] = 0.15f; red.color[3] = 1.0f;
        red.texture = 0;
        r.projectileMatNpc = static_cast<int>(r.materials.size());
        r.materials.push_back(red);
        GpuMaterial cyan{};
        cyan.color[0] = 0.25f; cyan.color[1] = 2.4f; cyan.color[2] = 3.2f; cyan.color[3] = 1.0f;
        cyan.texture = 0;
        r.projectileMatPlayer = static_cast<int>(r.materials.size());
        r.materials.push_back(cyan);
        GpuMaterial orange{};
        orange.color[0] = 4.0f; orange.color[1] = 1.7f; orange.color[2] = 0.25f; orange.color[3] = 1.0f;
        orange.texture = 0;
        r.projectileMatExplosion = static_cast<int>(r.materials.size());
        r.materials.push_back(orange);
    }
    const float axes[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    const int faces[8][3] = {
        {0, 2, 4}, {2, 1, 4}, {1, 3, 4}, {3, 0, 4},
        {2, 0, 5}, {1, 2, 5}, {3, 1, 5}, {0, 3, 5},
    };
    uint32_t first = static_cast<uint32_t>(allIndices.size());
    for (const auto& f : faces) {
        float a[3], b[3], c[3];
        for (int k = 0; k < 3; ++k) {
            a[k] = axes[f[0]][k]; b[k] = axes[f[1]][k]; c[k] = axes[f[2]][k];
        }
        float u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
        float v[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        float n[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
        float nl = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (nl > 1e-6f) { n[0] /= nl; n[1] /= nl; n[2] /= nl; }
        float* pts[3] = {a, b, c};
        for (int pass = 0; pass < 2; ++pass) {
            int order[3] = {0, 1, 2};
            if (pass) std::swap(order[1], order[2]);
            for (int k = 0; k < 3; ++k) {
                Vertex vert{};
                for (int j = 0; j < 3; ++j) {
                    vert.pos[j] = pts[order[k]][j];
                    vert.normal[j] = n[j];
                }
                vert.uv[0] = vert.uv[1] = 0.5f;
                allVertices.push_back(vert);
                allIndices.push_back(static_cast<uint32_t>(allVertices.size() - 1));
            }
        }
    }
    uint32_t count = static_cast<uint32_t>(allIndices.size()) - first;
    for (int i = 0; i < fldata::npc::kMaxProjectiles; ++i) {
        DrawCmd cmd{};
        cmd.firstIndex = first;
        cmd.indexCount = count;
        cmd.material = static_cast<uint32_t>(r.projectileMatNpc);
        cmd.objectId = 5;
        cmd.instance = static_cast<uint32_t>(i);
        r.draws.push_back(cmd);
    }
    for (int i = 0; i < fldata::npc::kMaxExplosions; ++i) {
        DrawCmd cmd{};
        cmd.firstIndex = first;
        cmd.indexCount = count;
        cmd.material = static_cast<uint32_t>(r.projectileMatExplosion);
        cmd.objectId = 6;
        cmd.instance = static_cast<uint32_t>(i);
        r.draws.push_back(cmd);
    }
}

void unloadScene(Renderer& r) {
    vkDeviceWaitIdle(r.device);
    if (r.vertexBuffer != VK_NULL_HANDLE) vkDestroyBuffer(r.device, r.vertexBuffer, nullptr);
    if (r.vertexMemory != VK_NULL_HANDLE) vkFreeMemory(r.device, r.vertexMemory, nullptr);
    if (r.indexBuffer != VK_NULL_HANDLE) vkDestroyBuffer(r.device, r.indexBuffer, nullptr);
    if (r.indexMemory != VK_NULL_HANDLE) vkFreeMemory(r.device, r.indexMemory, nullptr);
    r.vertexBuffer = VK_NULL_HANDLE;
    r.vertexMemory = VK_NULL_HANDLE;
    r.indexBuffer = VK_NULL_HANDLE;
    r.indexMemory = VK_NULL_HANDLE;
    r.draws.clear();
    r.instances.clear();
    r.systemObjects.clear();
    for (int t = 0; t < 4; ++t) r.npcModelDraws[t].clear();
    r.npcLoaded = false;
    g_npcWorld = fldata::npc::World{};
    g_population = fldata::population::SystemPopulation{};
    g_spawner.sys = nullptr;
    g_spawner.tradeHubs.clear();
    g_spawner.lastEncounter.clear();
    g_spawner.lastFaction.clear();
    g_spawner.lastShip.clear();
    g_spawner.lastZone.clear();
    g_spawner.spawnedTotal = 0;
    g_spawner.despawnedTotal = 0;
    r.indexCount = 0;
    r.modelLoaded = false;
}

bool loadScene(Renderer& r, fldata::Vfs& vfs, AssetStore& assets,
                const std::string& shipModel, const std::string& shipMat,
                const std::string& systemNick, const std::string& spawnNick,
                bool gateSpawn, bool nearGate, bool nearLane, float outSpawnPos[3], float& outYaw) {
    unloadScene(r);
    std::vector<Vertex> allVertices;
    std::vector<uint32_t> allIndices;
    if (!assets.ok) {
        setSceneInfo("Error: fallback texture upload failed");
        return false;
    }
    ModelStats ship{};
    if (!appendModel(r, assets, vfs, shipModel, std::vector<std::string>{shipMat}, 0,
                     allVertices, allIndices, ship, r.draws)) return false;
    for (int a = 0; a < 3; ++a) r.center[a] = ship.center[a];
    r.radius = ship.radius;
    r.shipTris = ship.tris;

    size_t loadedObjects = 0;
    size_t resolvedObjects = 0;
    size_t uniqueModels = 0;
    size_t systemDrawRefs = 0;
    uint32_t systemTrisLoaded = 0;
    std::string spawnName;
    float spawnTarget[3] = {0, 0, 0};
    float spawnRadius = 0.0f;
    bool spawnFound = false;
    std::vector<std::string> loadErrors;
    std::unordered_map<std::string, int> infoByNickname;

    fldata::SystemDefinition def;
    std::string sysErr;
    bool sysOk = fldata::loadSystem(vfs, systemNick, def, &sysErr);
    if (!sysOk) {
        setSceneInfo("Error: failed to load system " + systemNick + ": " + sysErr);
        LOGE("failed to load system %s: %s", systemNick.c_str(), sysErr.c_str());
        return false;
    } else {
        loadErrors = def.failures;
        struct LoadedModel {
            bool attempted = false;
            bool ok = false;
            std::vector<DrawCmd> draws;
            ModelStats stats;
        };
        std::unordered_map<std::string, LoadedModel> models;
        models.reserve(40);
        for (const fldata::SystemObject& obj : def.objects) {
            if (!obj.resolved) continue;
            ++resolvedObjects;
            std::string key = obj.modelPath;
            for (char& c : key) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            LoadedModel& lm = models[key];
            if (!lm.attempted) {
                lm.attempted = true;
                lm.ok = appendModel(r, assets, vfs, obj.modelPath, obj.materialLibraries, 3,
                                    allVertices, allIndices, lm.stats, lm.draws);
                if (lm.ok) ++uniqueModels;
            }
            if (!lm.ok) {
                loadErrors.push_back(obj.nickname + ": model load failed (" + obj.modelPath + ")");
                continue;
            }
            SystemInstance inst{};
            float model[16];
            float rot[9];
            fldata::objectModelMatrix(obj, model, rot);
            std::memcpy(inst.model, model, sizeof(inst.model));
            std::memcpy(inst.rot, rot, sizeof(inst.rot));
            for (int a = 0; a < 3; ++a) {
                inst.center[a] = rot[a * 3 + 0] * lm.stats.center[0] +
                                 rot[a * 3 + 1] * lm.stats.center[1] +
                                 rot[a * 3 + 2] * lm.stats.center[2] + obj.pos[a];
            }
            inst.radius = lm.stats.radius;
            uint32_t instIdx = static_cast<uint32_t>(r.instances.size());
            r.instances.push_back(inst);
            for (const DrawCmd& t : lm.draws) {
                DrawCmd d = t;
                d.objectId = 3;
                d.instance = instIdx;
                r.draws.push_back(d);
                ++systemDrawRefs;
            }
            SystemObjectInfo info{};
            info.nickname = obj.nickname;
            info.archetype = obj.archetype;
            info.archetypeType = obj.archetypeType;
            info.base = obj.base;
            info.idsName = obj.idsName;
            info.dockable = obj.dockable;
            info.isJumpGate = obj.isJumpGate;
            info.isJumpHole = obj.isJumpHole;
            info.gotoSystem = obj.gotoSystem;
            info.gotoObject = obj.gotoObject;
            info.gotoEffect = obj.gotoEffect;
            info.isTradelaneRing = obj.isTradelaneRing;
            info.prevRing = obj.prevRing;
            info.nextRing = obj.nextRing;
            info.tradelaneSpaceName = obj.tradelaneSpaceName;
            for (int a = 0; a < 3; ++a) info.pos[a] = inst.center[a];
            info.radius = inst.radius;
            info.solarRadius = obj.solarRadius;
            infoByNickname[info.nickname] = static_cast<int>(r.systemObjects.size());
            {
                std::lock_guard<std::mutex> lock(g_namesMutex);
                rememberNickLocked(info.nickname, info.idsName);
                if (!info.base.empty()) rememberNickLocked(info.base, info.idsName);
            }
            r.systemObjects.push_back(info);
            systemTrisLoaded += lm.stats.tris;
            ++loadedObjects;
            bool isJumpable = (obj.isJumpGate || obj.isJumpHole) && !obj.gotoSystem.empty() &&
                              !obj.gotoObject.empty();
            bool isLaneStart = nearLane && obj.isTradelaneRing &&
                               obj.prevRing.empty() && !obj.nextRing.empty();
            if (!spawnFound && (nearLane ? isLaneStart : (nearGate ? isJumpable : obj.nickname == spawnNick))) {
                spawnFound = true;
                spawnName = obj.nickname;
                for (int a = 0; a < 3; ++a) spawnTarget[a] = obj.pos[a];
                spawnRadius = std::max(obj.solarRadius, inst.radius);
            }
        }
    }
    r.systemTrisLoaded = systemTrisLoaded;

    if (!g_npcCatalogLoaded) {
        std::string catErr;
        g_npcCatalogLoaded = fldata::npc::loadCatalogFromVfs(vfs, g_npcCatalog, &catErr);
        if (!g_npcCatalogLoaded) {
            LOGE("npc catalog failed: %s", catErr.c_str());
        } else {
            for (int t = 0; t < 4; ++t) {
                LOGI("npc catalog type[%d]: %s dmg=%.1f shield=%.0f model=%s", t,
                     g_npcCatalog.npcTypes[t].nickname.c_str(),
                     g_npcCatalog.npcTypes[t].weapon.damage,
                     g_npcCatalog.npcTypes[t].shield.maxCapacity,
                     g_npcCatalog.npcTypes[t].modelPath.c_str());
            }
            LOGI("npc catalog: player=%s guns=%d dmg=%.1f muzzle=%.0f",
                 g_npcCatalog.player.nickname.c_str(), g_npcCatalog.player.gunCount,
                 g_npcCatalog.player.weapon.damage, g_npcCatalog.player.weapon.muzzleVelocity);
        }
    }
    if (g_npcCatalogLoaded && !g_stockCaptured) {
        g_stockWeapon = g_npcCatalog.player.weapon;
        g_stockShield = g_npcCatalog.player.shield;
        g_stockGunCount = std::max(1, g_npcCatalog.player.gunCount);
        g_stockCaptured = true;
    }
    if (g_npcCatalogLoaded) {
        using namespace fldata::npc;
        std::vector<Obstacle> obstacles;
        for (const auto& so : r.systemObjects) {
            float rad = std::max(so.radius, so.solarRadius);
            if (rad > 20.0f) obstacles.push_back({{so.pos[0], so.pos[1], so.pos[2]}, rad});
        }
        std::vector<std::vector<Vec3>> routes = {{{0.0f, 0.0f, 0.0f}}};
        if (systemNick == "Li01") {
            auto findPos = [&](const std::string& nick, Vec3& out) -> bool {
                for (const auto& so : r.systemObjects) {
                    if (so.nickname == nick) {
                        out = {so.pos[0], so.pos[1], so.pos[2]};
                        return true;
                    }
                }
                return false;
            };
            Vec3 manh, depotP, depotH, ring147;
            if (findPos("Li01_08", manh) && findPos("Li01_08_depot_polymers", depotP) &&
                findPos("Li01_08_depot_hydrocarbons", depotH) &&
                findPos("Li01_Trade_Lane_Ring_147", ring147)) {
                // Derived from real Li01 object positions, with standoff offsets so
                // patrol legs stay clear of station/depot meshes and pass the spawn corridor.
                std::vector<Vec3> routeA = {
                    add(manh, {0, 250, 2050}),
                    add(manh, {-800, 250, 650}),
                    add(depotP, {0, 250, 500}),
                    add(ring147, {0, 250, 450}),
                };
                std::vector<Vec3> routeB = {
                    add(manh, {0, 200, 1950}),
                    add(ring147, {-150, 320, 300}),
                    add(depotH, {-200, 300, 450}),
                    add(manh, {650, 300, 700}),
                };
                routes = {routeA, routeB};
            }
        }
        int loadedTypes = 0;
        for (int t = 0; t < 4; ++t) {
            if (g_npcCatalog.npcTypes[t].nickname.empty() ||
                g_npcCatalog.npcTypes[t].modelPath.empty()) continue;
            ModelStats st{};
            std::string modelDataPath = "DATA/" + g_npcCatalog.npcTypes[t].modelPath;
            if (appendModel(r, assets, vfs, modelDataPath,
                            g_npcCatalog.npcTypes[t].materialLibraries, 4, allVertices,
                            allIndices, st, r.npcModelDraws[t])) {
                for (int a = 0; a < 3; ++a) r.npcModelCenter[t][a] = st.center[a];
                r.npcModelRadius[t] = st.radius;
                for (DrawCmd& c : r.npcModelDraws[t]) c.npcType = t;
                ++loadedTypes;
            } else {
                LOGE("npc model failed: %s", g_npcCatalog.npcTypes[t].modelPath.c_str());
            }
        }
        initWorld(g_npcWorld, g_npcCatalog, routes, obstacles);
        if (loadedTypes > 0) {
            r.npcLoaded = true;
            for (int i = 0; i < kMaxNpcs; ++i) {
                for (int t = 0; t < 4; ++t) {
                    for (const DrawCmd& tpl : r.npcModelDraws[t]) {
                        DrawCmd cmd = tpl;
                        cmd.objectId = 4;
                        cmd.instance = static_cast<uint32_t>(i);
                        cmd.npcType = t;
                        r.draws.push_back(cmd);
                    }
                }
            }
        }
        std::string popErr;
        bool popOk = fldata::population::loadSystemPopulation(vfs, systemNick, g_population, &popErr);
        if (popOk && !g_population.zones.empty()) {
            std::vector<Vec3> hubs;
            for (const auto& so : r.systemObjects) {
                if (so.dockable && !so.base.empty())
                    hubs.push_back({so.pos[0], so.pos[1], so.pos[2]});
            }
            const auto& ps = g_population.stats;
            LOGI("population: system=%s ok=1 zones=%d popZones=%d encDecl=%d encLoaded=%d "
                 "formations=%d formTpl=%d npcShips=%d factions=%d classes=%d "
                 "unresEnc=%d unNpc=%d unFac=%d unClass=%d unArch=%d",
                 systemNick.c_str(), ps.zones, ps.populatedZones,
                 ps.encountersDeclared, ps.encountersLoaded, ps.formations,
                 ps.formationTemplates, static_cast<int>(g_population.npcShips.size()),
                 static_cast<int>(g_population.factions.size()),
                 static_cast<int>(g_population.shipClasses.size()),
                 ps.unresolvedEncounters, ps.unresolvedNpcShips, ps.unresolvedFactions,
                 ps.unresolvedShipClasses, ps.unresolvedArchetypes);
            g_spawner.reset(&g_population, g_npcWorld, g_npcCatalog, 0x26u, hubs,
                            {spawnTarget[0], spawnTarget[1], spawnTarget[2]});
            LOGI("population: active=%d last=%s/%s/%s",
                 g_spawner.activePopulation(g_npcWorld), g_spawner.lastEncounter.c_str(),
                 g_spawner.lastFaction.c_str(), g_spawner.lastShip.c_str());
        } else {
            LOGI("population: system=%s fallback legacy (%s)", systemNick.c_str(), popErr.c_str());
        }
    }

    appendStarfield(r, allVertices, allIndices);
    appendProjectileMesh(r, allVertices, allIndices);
    uint32_t totalTris = static_cast<uint32_t>(allIndices.size() / 3);
    if (!createHostBuffer(r, r.vertexBuffer, r.vertexMemory, allVertices.data(),
                          allVertices.size() * sizeof(Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT)) {
        setSceneInfo("Error: vertex buffer creation failed");
        return false;
    }
    if (!createHostBuffer(r, r.indexBuffer, r.indexMemory, allIndices.data(),
                          allIndices.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT)) {
        setSceneInfo("Error: index buffer creation failed");
        return false;
    }
    r.indexCount = static_cast<uint32_t>(allIndices.size());
    r.modelLoaded = true;

    fldata::tradelane::RingGraph graph = fldata::tradelane::buildRingGraph(def);
    for (auto& node : graph.rings) {
        auto it = infoByNickname.find(node.nickname);
        if (it == infoByNickname.end()) {
            node.objectIndex = -1;
            continue;
        }
        node.objectIndex = it->second;
        for (int a = 0; a < 3; ++a) node.pos[a] = r.systemObjects[it->second].pos[a];
    }
    {
        std::lock_guard<std::mutex> lock(g_flightMutex);
        g_ringGraph = graph;
        g_tradelane = fldata::tradelane::TransitState{};
    }
    if (nearLane && !graph.lanes.empty()) {
        const auto& lane = graph.lanes.front();
        if (lane.rings.size() >= 2) {
            const auto& a = graph.rings[lane.rings[0]];
            const auto& b = graph.rings[lane.rings[1]];
            float dir[3] = {b.pos[0] - a.pos[0], b.pos[1] - a.pos[1], b.pos[2] - a.pos[2]};
            float dl = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
            if (dl < 1.0e-4f) { dir[0] = 0.0f; dir[1] = 0.0f; dir[2] = -1.0f; }
            else { for (int a2 = 0; a2 < 3; ++a2) dir[a2] /= dl; }
            for (int a2 = 0; a2 < 3; ++a2) outSpawnPos[a2] = a.pos[a2] - dir[a2] * 600.0f;
            outYaw = std::atan2(dir[0], -dir[2]);
            spawnName = a.nickname;
            gateSpawn = false;
        }
    } else if (gateSpawn && spawnFound) {
        // Arrive at a safe offset outside the matching gate, facing outward.
        float dir[3] = {spawnTarget[0], spawnTarget[1], spawnTarget[2]};
        float dl = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
        if (dl < 1.0e-4f) { dir[0] = 0.0f; dir[1] = 0.0f; dir[2] = 1.0f; }
        else { for (int a = 0; a < 3; ++a) dir[a] /= dl; }
        float offset = std::max(spawnRadius, 300.0f) + 600.0f;
        for (int a = 0; a < 3; ++a) outSpawnPos[a] = spawnTarget[a] + dir[a] * offset;
        outYaw = std::atan2(dir[0], -dir[2]);
    } else if (spawnFound) {
        // Initial spawn: 2400 m in front (+Z) of Manhattan (Li01_08), facing -Z.
        outSpawnPos[0] = spawnTarget[0];
        outSpawnPos[1] = spawnTarget[1] + 300.0f;
        outSpawnPos[2] = spawnTarget[2] + 2400.0f;
        outYaw = 0.0f;
    } else {
        outSpawnPos[0] = 0.0f;
        outSpawnPos[1] = 300.0f;
        outSpawnPos[2] = 2400.0f;
        outYaw = 0.0f;
    }

    size_t totalObjects = sysOk ? static_cast<size_t>(def.totalObjectSections) : 0;
    std::string failText;
    for (size_t i = 0; i < loadErrors.size() && i < 4; ++i) {
        if (i) failText += "; ";
        failText += loadErrors[i];
    }
    if (loadErrors.size() > 4) failText += "; ...";
    char info[1024];
    std::snprintf(info, sizeof(info),
                  "%s: loaded %zu/%zu objects (resolved %zu, failures=%zu%s%s) | models=%zu draws=%zu (%zu sys refs) tris=%u (sys %u) | ship %u tris | stars=%d | mats=%zu tex=%zu (%.1f MB) | drawsTotal=%zu geo=%u | %ux%u",
                  systemNick.c_str(),
                  loadedObjects, totalObjects, resolvedObjects, loadErrors.size(),
                  failText.empty() ? "" : " [", failText.empty() ? "" : (failText + "]").c_str(),
                  uniqueModels, r.draws.size(), systemDrawRefs, totalTris, systemTrisLoaded,
                  ship.tris, kStarCount, r.materials.size(), r.textures.size(),
                  static_cast<double>(r.textureBytes) / (1024.0 * 1024.0),
                  r.draws.size(), r.indexCount, r.extent.width, r.extent.height);
    LOGI("%s", info);
    LOGI("spawn: %s near %s at (%.0f, %.0f, %.0f) yaw=%.2f",
         systemNick.c_str(), spawnName.c_str(), outSpawnPos[0], outSpawnPos[1], outSpawnPos[2], outYaw);
    setSceneInfo(info);
    return true;
}

void mat4Identity(float m[16]) {
    std::fill(m, m + 16, 0.0f);
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

void mat4Perspective(float m[16], float fovy, float aspect, float nearZ, float farZ) {
    std::fill(m, m + 16, 0.0f);
    float f = 1.0f / std::tan(fovy * 0.5f);
    m[0] = f / aspect;
    // Vulkan NDC +y points down, so negate to keep world +y up and CCW front faces.
    m[5] = -f;
    m[10] = farZ / (nearZ - farZ);
    m[11] = -1.0f;
    m[14] = nearZ * farZ / (nearZ - farZ);
}

void mat4LookAt(float m[16], const float eye[3], const float target[3], const float up[3]) {
    float f[3] = {target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]};
    float fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (fl > 1e-6f) { f[0] /= fl; f[1] /= fl; f[2] /= fl; }
    float s[3] = {f[1] * up[2] - f[2] * up[1], f[2] * up[0] - f[0] * up[2], f[0] * up[1] - f[1] * up[0]};
    float sl = std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
    if (sl > 1e-6f) { s[0] /= sl; s[1] /= sl; s[2] /= sl; }
    float u[3] = {s[1] * f[2] - s[2] * f[1], s[2] * f[0] - s[0] * f[2], s[0] * f[1] - s[1] * f[0]};
    m[0] = s[0]; m[4] = s[1]; m[8] = s[2]; m[12] = -(s[0] * eye[0] + s[1] * eye[1] + s[2] * eye[2]);
    m[1] = u[0]; m[5] = u[1]; m[9] = u[2]; m[13] = -(u[0] * eye[0] + u[1] * eye[1] + u[2] * eye[2]);
    m[2] = -f[0]; m[6] = -f[1]; m[10] = -f[2]; m[14] = (f[0] * eye[0] + f[1] * eye[1] + f[2] * eye[2]);
    m[3] = 0; m[7] = 0; m[11] = 0; m[15] = 1;
}

void mat4Mul(float out[16], const float a[16], const float b[16]) {
    float tmp[16];
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) {
            float v = 0;
            for (int k = 0; k < 4; ++k) v += a[k * 4 + r] * b[c * 4 + k];
            tmp[c * 4 + r] = v;
        }
    }
    std::memcpy(out, tmp, sizeof(tmp));
}

bool renderFrame(Renderer& r, uint64_t& frame, std::chrono::steady_clock::time_point start) {
    uint32_t imageIndex = 0;
    VkResult res;
    do {
        res = vkAcquireNextImageKHR(r.device, r.swapchain, 100000000ULL,
                                    r.imageAvailable, VK_NULL_HANDLE, &imageIndex);
    } while (res == VK_TIMEOUT && g_running.load());
    if (res == VK_TIMEOUT) return false;
    // SUBOPTIMAL only means the WSI will rotate to the panel (preTransform is
    // IDENTITY); the image is still presentable, so don't churn swapchains.
    if (res == VK_ERROR_OUT_OF_DATE_KHR) {
        LOGI("vkAcquireNextImageKHR returned %s, recreating swapchain", vkResultName(res));
        return recreateSwapchain(r);
    }
    if (res != VK_SUBOPTIMAL_KHR && !vkOk(res, "vkAcquireNextImageKHR")) return false;

    vkResetFences(r.device, 1, &r.inFlight);
    vkResetCommandBuffer(r.commandBuffer, 0);

    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (!vkOk(vkBeginCommandBuffer(r.commandBuffer, &begin), "vkBeginCommandBuffer")) return false;

    VkImage swapImage = r.swapImages[imageIndex];
    VkImageMemoryBarrier swapToDst{};
    swapToDst.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    swapToDst.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    swapToDst.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    swapToDst.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    swapToDst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    swapToDst.image = swapImage;
    swapToDst.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    swapToDst.subresourceRange.levelCount = 1;
    swapToDst.subresourceRange.layerCount = 1;
    swapToDst.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(r.commandBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &swapToDst);

    double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    VkClearValue clears[3]{};
    float clearMix = std::max(0.0f, std::min(1.0f, g_jumpFade));
    clears[0].color.float32[0] = 0.02f + (0.65f - 0.02f) * clearMix;
    clears[0].color.float32[1] = 0.04f + (0.85f - 0.04f) * clearMix;
    clears[0].color.float32[2] = 0.08f + (1.00f - 0.08f) * clearMix;
    clears[0].color.float32[3] = 1.0f;
    clears[1].color.float32[0] = clears[0].color.float32[0];
    clears[1].color.float32[1] = clears[0].color.float32[1];
    clears[1].color.float32[2] = clears[0].color.float32[2];
    clears[1].color.float32[3] = 1.0f;
    clears[1].depthStencil.depth = 1.0f;
    clears[1].depthStencil.stencil = 0;
    clears[2].depthStencil.depth = 1.0f;
    clears[2].depthStencil.stencil = 0;

    VkRenderPassBeginInfo rp{};
    rp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rp.renderPass = r.renderPass;
    rp.framebuffer = r.sceneFramebuffer;
    rp.renderArea.offset = {0, 0};
    rp.renderArea.extent = r.sceneExtent;
    rp.clearValueCount = r.sceneSamples != VK_SAMPLE_COUNT_1_BIT ? 3u : 2u;
    rp.pClearValues = clears;
    vkCmdBeginRenderPass(r.commandBuffer, &rp, VK_SUBPASS_CONTENTS_INLINE);

    if (r.modelLoaded && r.pipeline != VK_NULL_HANDLE && !r.draws.empty()) {
        VkViewport vp{};
        vp.x = 0.0f;
        vp.y = 0.0f;
        vp.width = static_cast<float>(r.sceneExtent.width);
        vp.height = static_cast<float>(r.sceneExtent.height);
        vp.minDepth = 0.0f;
        vp.maxDepth = 1.0f;
        VkRect2D sc{{0, 0}, r.sceneExtent};
        vkCmdSetViewport(r.commandBuffer, 0, 1, &vp);
        vkCmdSetScissor(r.commandBuffer, 0, 1, &sc);
        vkCmdBindPipeline(r.commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, r.pipeline);

        fldata::flight::State st;
        {
            std::lock_guard<std::mutex> lock(g_flightMutex);
            st = g_flight;
        }
        float fwd[3];
        fldata::flight::forward(st, fwd);
        float basis[3][3];
        fldata::flight::basis(st, basis);

        float aspect = static_cast<float>(r.sceneExtent.width) / static_cast<float>(r.sceneExtent.height);
        float camBack = std::max(22.0f, r.radius * 4.5f);
        float camUp = std::max(5.0f, r.radius * 1.2f);
        float eye[3] = {st.pos[0] - fwd[0] * camBack, st.pos[1] - fwd[1] * camBack + camUp,
                        st.pos[2] - fwd[2] * camBack};
        float target[3] = {st.pos[0] + fwd[0] * 60.0f, st.pos[1] + fwd[1] * 60.0f,
                           st.pos[2] + fwd[2] * 60.0f};
        const float up[3] = {0.0f, 1.0f, 0.0f};
        float proj[16], view[16], vpMat[16], viewRot[16], starVP[16];
        mat4Perspective(proj, 0.9f, aspect, kNearPlane, kFarPlane);
        mat4LookAt(view, eye, target, up);
        mat4Mul(vpMat, proj, view);
        {
            fldata::docking::State dockSnap;
            int targetIdx = -1;
            {
                std::lock_guard<std::mutex> lock(g_flightMutex);
                dockSnap = g_dock;
                targetIdx = g_targetIndex;
            }
            int shownIdx = (dockSnap.phase != fldata::docking::Phase::Free && dockSnap.dockedIndex >= 0)
                               ? dockSnap.dockedIndex
                               : targetIdx;
            float out[5] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
            if (shownIdx >= 0 && shownIdx < static_cast<int>(r.systemObjects.size())) {
                const auto& o = r.systemObjects[shownIdx];
                out[0] = 1.0f;
                float dx = o.pos[0] - st.pos[0];
                float dy = o.pos[1] - st.pos[1];
                float dz = o.pos[2] - st.pos[2];
                out[4] = std::sqrt(dx * dx + dy * dy + dz * dz);
                float cx = vpMat[0] * o.pos[0] + vpMat[4] * o.pos[1] + vpMat[8] * o.pos[2] + vpMat[12];
                float cy = vpMat[1] * o.pos[0] + vpMat[5] * o.pos[1] + vpMat[9] * o.pos[2] + vpMat[13];
                float cw = vpMat[3] * o.pos[0] + vpMat[7] * o.pos[1] + vpMat[11] * o.pos[2] + vpMat[15];
                if (cw > kNearPlane) {
                    float nx = (cx / cw) * 0.5f + 0.5f;
                    float ny = (cy / cw) * 0.5f + 0.5f;
                    out[2] = nx;
                    out[3] = ny;
                    if (nx >= 0.0f && nx <= 1.0f && ny >= 0.0f && ny <= 1.0f) out[1] = 1.0f;
                }
            }
            std::lock_guard<std::mutex> lock(g_infoMutex);
            std::memcpy(g_targetScreen, out, sizeof(out));
            g_dockPhase = static_cast<int>(dockSnap.phase);
        }
        std::memcpy(viewRot, view, sizeof(viewRot));
        viewRot[12] = viewRot[13] = viewRot[14] = 0.0f;
        mat4Mul(starVP, proj, viewRot);

        float shipModel[16];
        mat4Identity(shipModel);
        for (int c = 0; c < 3; ++c) {
            shipModel[c * 4 + 0] = basis[0][c];
            shipModel[c * 4 + 1] = basis[1][c];
            shipModel[c * 4 + 2] = basis[2][c];
        }
        for (int a = 0; a < 3; ++a) {
            float rc = basis[a][0] * r.center[0] + basis[a][1] * r.center[1] + basis[a][2] * r.center[2];
            shipModel[12 + a] = st.pos[a] - rc;
        }
        float shipMvp[16];
        mat4Mul(shipMvp, vpMat, shipModel);

        static int flightInfoTick = 0;
        static int fpsFrames = 0;
        static auto fpsLast = std::chrono::steady_clock::now();
        static float hudFps = 0.0f;
        ++fpsFrames;
        {
            auto now = std::chrono::steady_clock::now();
            float elapsed = std::chrono::duration<float>(now - fpsLast).count();
            if (elapsed >= 0.5f) {
                hudFps = static_cast<float>(fpsFrames) / elapsed;
                fpsFrames = 0;
                fpsLast = now;
            }
        }
        ++flightInfoTick;
        if (flightInfoTick % 20 == 0) {
            std::string nearName = "none";
            int nearIds = 0;
            float nearDist = -1.0f;
            for (const SystemObjectInfo& o : r.systemObjects) {
                float dx = o.pos[0] - st.pos[0], dy = o.pos[1] - st.pos[1], dz = o.pos[2] - st.pos[2];
                float d = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (d < nearDist || nearDist < 0.0f) {
                    nearDist = d;
                    nearName = o.nickname;
                    nearIds = o.idsName;
                }
            }
            nearName = resolveResourceName(nearIds, nearName);
            int npcAlive = fldata::npc::aliveNpcCount(g_npcWorld);
            char fi[768];
            std::snprintf(fi, sizeof(fi),
                          "Flight: speed=%.0f m/s pos=(%.0f, %.0f, %.0f) yaw=%.2f pitch=%.2f roll=%.2f | nearest %s %.0f m | fps=%.0f draws=%u tris=%u | combat HULL=%.0f SHIELD=%.0f NPCs=%d kills=%d | pop=%d/%d zone=%s enc=%s fac=%s ship=%s",
                          st.speed, st.pos[0], st.pos[1], st.pos[2], st.yaw, st.pitch, st.roll,
                          nearName.c_str(), nearDist < 0.0f ? 0.0f : nearDist, hudFps,
                          r.drawnCalls, r.drawnTris, g_npcWorld.playerHull, g_npcWorld.playerShield,
                          npcAlive, g_npcWorld.npcKills,
                          g_spawner.activePopulation(g_npcWorld), fldata::npc::kMaxNpcs,
                          g_spawner.lastZone.c_str(), g_spawner.lastEncounter.c_str(),
                          g_spawner.lastFaction.c_str(), g_spawner.lastShip.c_str());
            auto hudBar = [](float v, float m) {
                int fill = m > 0.0f ? static_cast<int>(v / m * 10.0f + 0.5f) : 0;
                if (fill < 0) fill = 0;
                if (fill > 10) fill = 10;
                return std::string(static_cast<size_t>(fill), '#') +
                       std::string(static_cast<size_t>(10 - fill), '-');
            };
            std::string targetName = "none";
            if (g_targetIndex >= 0 && g_targetIndex < static_cast<int>(r.systemObjects.size())) {
                const auto& to = r.systemObjects[g_targetIndex];
                targetName = resolveResourceName(to.idsName, to.nickname);
            }
            float throttle = g_inputThrottle.load();
            long long hudCredits = 0;
            {
                std::lock_guard<std::mutex> lock(g_tradeMutex);
                hudCredits = g_playerState.credits;
            }
            char ci[640];
            std::snprintf(ci, sizeof(ci),
                          "HULL     [%s] %.0f/%.0f\nSHIELD   [%s] %.0f/%.0f\nTHROTTLE [%s] %+d%%\nSPEED    %.0f m/s   TARGET %s\nCREDITS  $%lld   NPCs %d/%d   KILLS %d\nShots P%d N%d   Hits P%d N%d",
                          hudBar(g_npcWorld.playerHull, g_npcWorld.playerMaxHull).c_str(),
                          g_npcWorld.playerHull, g_npcWorld.playerMaxHull,
                          hudBar(g_npcWorld.playerShield, g_npcWorld.playerMaxShield).c_str(),
                          g_npcWorld.playerShield, g_npcWorld.playerMaxShield,
                          hudBar(throttle, 1.0f).c_str(), static_cast<int>(throttle * 100.0f + (throttle >= 0 ? 0.5f : -0.5f)),
                          st.speed, targetName.c_str(), hudCredits, npcAlive, fldata::npc::kMaxNpcs,
                          g_npcWorld.npcKills, g_npcWorld.playerShots, g_npcWorld.npcShots,
                          g_npcWorld.playerHits, g_npcWorld.npcHits);
            std::string missionLine = "MISSION: none (job board at " +
                                      resolveNickname("Li01_08_base") + ")";
            std::string campaignLine;
            std::string spaceHud;
            {
                std::lock_guard<std::mutex> lock(g_tradeMutex);
                const auto& m = g_playerState.mission;
                std::ostringstream ms;
                if (m.active) {
                    ms << "MISSION: " << localizeNicknames(m.title)
                       << " | target=" << localizeNicknames(m.targetName)
                       << " | progress=" << m.progress << "/" << m.targetCount;
                    if (m.kind == fldata::mission::Courier) {
                        ms << " | dock at " << localizeNicknames(m.targetBase);
                    } else {
                        ms << " | marked NPC=TARGET:" << localizeNicknames(m.targetName);
                    }
                    ms << " | reward=$" << m.reward;
                }
                if (!g_missionNotice.empty()) ms << " || " << localizeNicknames(g_missionNotice);
                if (!ms.str().empty()) missionLine = ms.str();
                campaignLine =
                    campaignLineFor(g_playerState.campaignMission, g_playerState.campaignStage);
                if (g_campaignInterpreter.spaceActive() ||
                    g_campaignInterpreter.missionFailed()) {
                    spaceHud = "OBJECTIVE: " +
                        g_campaignInterpreter.objectiveText(g_nameResolver);
                    if (const auto* c = g_campaignInterpreter.currentComm())
                        spaceHud += "\nCOMM: " + c->speaker + ": " + c->message;
                    if (g_campaignInterpreter.missionFailed())
                        spaceHud += "\nMISSION FAILED";
                    else if (g_campaignInterpreter.missionSucceeded())
                        spaceHud += "\nMISSION COMPLETE";
                }
            }
            std::string combatText = ci;
            if (!spaceHud.empty()) combatText += "\n" + spaceHud;
            std::lock_guard<std::mutex> lock(g_infoMutex);
            g_flightInfo = (campaignLine.empty() ? "" : campaignLine + "\n") + std::string(fi) +
                           "\n" + missionLine;
            g_combatInfo = combatText;
        }
        if (flightInfoTick % 20 == 0) {
            fldata::docking::State dockSnap;
            fldata::tradelane::TransitState laneSnap;
            fldata::tradelane::RingGraph graphSnap;
            int targetIdx = -1;
            {
                std::lock_guard<std::mutex> lock(g_flightMutex);
                dockSnap = g_dock;
                targetIdx = g_targetIndex;
                laneSnap = g_tradelane;
                graphSnap = g_ringGraph;
            }
            int shownIdx = (dockSnap.phase != fldata::docking::Phase::Free && dockSnap.dockedIndex >= 0)
                               ? dockSnap.dockedIndex
                               : targetIdx;
            std::string targetInfo;
            std::string baseInfo;
            int targetAttitude = 0;
            if (laneSnap.phase != fldata::tradelane::Phase::Idle) {
                char lbuf[400];
                std::snprintf(lbuf, sizeof(lbuf),
                              "Tradelane: %s lane=%d dest=%d speed=%.0f m/s ring=%d/%d",
                              fldata::tradelane::phaseName(laneSnap.phase), laneSnap.laneId,
                              laneSnap.destinationTextId, laneSnap.speed, laneSnap.segment,
                              laneSnap.path.size() > 1 ? static_cast<int>(laneSnap.path.size()) - 1 : 0);
                targetInfo = lbuf;
            } else if (jumpActive()) {
                char jbuf[256];
                std::snprintf(jbuf, sizeof(jbuf), "Jumping to %s (exit %s) ...",
                              g_jump.destSystem.c_str(), g_jump.exitObject.c_str());
                targetInfo = jbuf;
            } else if (shownIdx >= 0 && shownIdx < static_cast<int>(r.systemObjects.size())) {
                const auto& o = r.systemObjects[shownIdx];
                float dx = o.pos[0] - st.pos[0];
                float dy = o.pos[1] - st.pos[1];
                float dz = o.pos[2] - st.pos[2];
                float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
                float surface = std::max(0.0f, dist - o.radius);
                bool inRange = surface <= kDockSurfaceRange;
                char tbuf[1400];
                bool jumpType = o.isJumpGate || o.isJumpHole;
                bool jumpable = jumpType && !o.gotoSystem.empty() && !o.gotoObject.empty();
                bool inJumpRange = jumpable && surface <= fldata::jump::kJumpRange;
                std::string jumpExtra;
                if (jumpType) {
                    char jbuf[320];
                    std::snprintf(jbuf, sizeof(jbuf),
                                  " | Jump=%s dest=%s exit=%s effect=%s",
                                  o.isJumpGate ? "JUMP_GATE" : "JUMP_HOLE",
                                  o.gotoSystem.empty() ? "(none)" : o.gotoSystem.c_str(),
                                  o.gotoObject.empty() ? "(none)" : o.gotoObject.c_str(),
                                  o.gotoEffect.empty() ? "(none)" : o.gotoEffect.c_str());
                    jumpExtra = jbuf;
                }
                std::string laneExtra;
                int ringNode = graphSnap.findRingByObject(shownIdx);
                if (ringNode >= 0) {
                    const auto& node = graphSnap.rings[ringNode];
                    bool inLaneRange = dist <= fldata::tradelane::kMountRange;
                    bool canEnter = inLaneRange && dockSnap.phase == fldata::docking::Phase::Free &&
                                    !jumpActive();
                    char lbuf[420];
                    std::snprintf(lbuf, sizeof(lbuf),
                                  " | Tradelane lane=%d role=%s prev=%s next=%s origin=%d dest=%d "
                                  "inLaneRange=%s (<=%.0f m) EnterLane=%s",
                                  node.laneId, fldata::tradelane::roleName(node.role),
                                  node.prevNickname.empty() ? "(none)" : node.prevNickname.c_str(),
                                  node.nextNickname.empty() ? "(none)" : node.nextNickname.c_str(),
                                  node.originTextId, node.destinationTextId,
                                  inLaneRange ? "YES" : "NO", fldata::tradelane::kMountRange,
                                  canEnter ? "YES" : "NO");
                    laneExtra = lbuf;
                }
                const std::string fallbackName = o.nickname;
                const std::string displayName = resolveResourceName(o.idsName, fallbackName);
                const std::string baseName =
                    o.base.empty() ? "(none)" : resolveNickname(o.base);
                std::snprintf(tbuf, sizeof(tbuf),
                              "TARGET: %s\nType: %s (%s)  base=%s  dockable=%s\nDistance: %.0f m  surface: %.0f m  inDockRange=%s (<=%.0f m)\nJumpable: %s  inJumpRange=%s (<=%.0f m)%s%s\nPhase: %s  ids_name=%d",
                              displayName.c_str(), o.archetype.c_str(), o.archetypeType.c_str(),
                              baseName.c_str(), o.dockable ? "YES" : "NO", dist, surface,
                              inRange ? "YES" : "NO", kDockSurfaceRange,
                              jumpable ? "YES" : "NO", inJumpRange ? "YES" : "NO",
                              fldata::jump::kJumpRange, jumpExtra.c_str(), laneExtra.c_str(),
                              fldata::docking::phaseName(dockSnap.phase), o.idsName);
                targetInfo = tbuf;
                std::string factionNick = g_factions.baseFactionFor(o.base);
                if (factionNick.empty()) factionNick = g_factions.baseFactionFor(o.nickname);
                if (!factionNick.empty()) {
                    float rep = 0.0f;
                    {
                        std::lock_guard<std::mutex> lock(g_tradeMutex);
                        rep = repForLocked(factionNick);
                    }
                    auto att = g_factions.attitude(rep);
                    targetAttitude = static_cast<int>(att);
                    char fbuf[256];
                    std::snprintf(fbuf, sizeof(fbuf),
                                  "Faction: %s (%s)  attitude: %s  rep=%+.2f",
                                  resolveNickname(factionNick).c_str(), factionNick.c_str(),
                                  attitudeLabel(att), rep);
                    targetInfo = fbuf + std::string("\n") + targetInfo;
                    if (dockSnap.phase == fldata::docking::Phase::Docked) {
                        baseInfo += fbuf;
                    }
                }
                if (dockSnap.phase == fldata::docking::Phase::Docked) {
                    char bbuf[512];
                    std::snprintf(bbuf, sizeof(bbuf),
                                  "BASE: %s\nStation: %s (%s)\nArchetype: %s (%s)\nids_name: %d\n\n"
                                  "Commodity dealer below. Tap LAUNCH to return to space.",
                                  displayName.c_str(), displayName.c_str(), o.nickname.c_str(),
                                  o.archetype.c_str(), o.archetypeType.c_str(), o.idsName);
                    baseInfo = std::string(bbuf) + baseInfo;
                }
            } else {
                const fldata::npc::Npc* nearestNpc = nullptr;
                float bestNpcDist = 1e30f;
                for (const auto& n : g_npcWorld.npcs) {
                    if (!n.active || !n.alive) continue;
                    float dx = n.pos.x - st.pos[0], dy = n.pos.y - st.pos[1],
                          dz = n.pos.z - st.pos[2];
                    float d = std::sqrt(dx * dx + dy * dy + dz * dz);
                    if (d < bestNpcDist) {
                        bestNpcDist = d;
                        nearestNpc = &n;
                    }
                }
                if (nearestNpc) {
                    auto att = g_factions.attitude(repForLocked(nearestNpc->faction));
                    char nbuf[384];
                    std::snprintf(nbuf, sizeof(nbuf),
                                  "TARGET: %s\nFaction: %s  attitude: %s (%s)\nDistance: %.0f m\nSHIELD [%.0f/%.0f]  HULL [%.0f/%.0f]\nTarget: none (tap TARGET)",
                                  nearestNpc->name.c_str(),
                                  resolveNickname(nearestNpc->faction).c_str(), attitudeLabel(att),
                                  nearestNpc->hostile ? "HOSTILE" : "NEUTRAL", bestNpcDist,
                                  nearestNpc->shield, nearestNpc->maxShield, nearestNpc->hull,
                                  nearestNpc->maxHull);
                    targetInfo = nbuf;
                    targetAttitude = static_cast<int>(att);
                } else {
                    targetInfo = std::string("Target: none (tap TARGET) | phase=") +
                                 fldata::docking::phaseName(dockSnap.phase);
                }
            }
            std::lock_guard<std::mutex> lock(g_infoMutex);
            g_targetInfo = targetInfo;
            g_baseInfo = baseInfo;
            g_targetAttitude = targetAttitude;
        }
        if (flightInfoTick % 120 == 0) {
            std::lock_guard<std::mutex> lock(g_infoMutex);
            LOGI("flight: %s", g_flightInfo.c_str());
        }

        for (int i = 0; i < fldata::npc::kMaxNpcs; ++i) {
            const fldata::npc::Npc& n = g_npcWorld.npcs[i];
            SystemInstance& ni = r.npcInstances[i];
            ni = SystemInstance{};
            if (!n.alive || !n.active) continue;
            float f[3] = {n.forward.x, n.forward.y, n.forward.z};
            float fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
            if (fl < 1e-5f) { f[0] = 0; f[1] = 0; f[2] = -1; fl = 1; }
            for (float& c : f) c /= fl;
            int type = std::max(0, std::min(3, n.typeIndex));
            const float* mc = r.npcModelCenter[type];
            fldata::npc::facingMatrices({f[0], f[1], f[2]}, ni.model, ni.rot);
            float rc[3];
            for (int a = 0; a < 3; ++a) {
                rc[a] = ni.rot[a * 3 + 0] * mc[0] + ni.rot[a * 3 + 1] * mc[1] + ni.rot[a * 3 + 2] * mc[2];
            }
            const float np[3] = {n.pos.x, n.pos.y, n.pos.z};
            for (int a = 0; a < 3; ++a) {
                ni.model[12 + a] = np[a] - rc[a];
                ni.center[a] = np[a];
            }
            ni.model[15] = 1.0f;
            ni.radius = r.npcModelRadius[type];
        }
        VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(r.commandBuffer, 0, 1, &r.vertexBuffer, &zero);
        vkCmdBindIndexBuffer(r.commandBuffer, r.indexBuffer, 0, VK_INDEX_TYPE_UINT32);
        uint32_t boundMaterial = UINT32_MAX;
        uint32_t drawnCalls = 0;
        uint32_t drawnTris = 0;
        for (int pass = 0; pass < 2; ++pass) {
            const int starBucketsShown =
                static_cast<int>(std::ceil(settingsCopy().starDensity * 10.0f - 0.001f));
            for (const DrawCmd& d : r.draws) {
                if ((d.objectId == 2) != (pass == 0)) continue;
                if (d.objectId == 2 && d.starBucket >= 0 && d.starBucket >= starBucketsShown) continue;
                uint32_t matSlot = d.material;
                const fldata::npc::Projectile* proj = nullptr;
                const fldata::npc::Explosion* expl = nullptr;
                if (d.objectId == 5) {
                    if (d.instance >= static_cast<uint32_t>(fldata::npc::kMaxProjectiles)) continue;
                    proj = &g_npcWorld.projectiles[d.instance];
                    if (!proj->active) continue;
                    int slot = proj->fromPlayer ? r.projectileMatPlayer : r.projectileMatNpc;
                    if (slot < 0) continue;
                    matSlot = static_cast<uint32_t>(slot);
                } else if (d.objectId == 6) {
                    if (d.instance >= static_cast<uint32_t>(fldata::npc::kMaxExplosions)) continue;
                    expl = &g_npcWorld.explosions[d.instance];
                    if (!expl->active) continue;
                }
                if (matSlot >= r.materials.size()) continue;
                const SystemInstance* inst = nullptr;
                if (d.objectId == 3 || d.objectId == 4) {
                    if (d.objectId == 3) {
                        if (d.instance >= r.instances.size()) continue;
                        inst = &r.instances[d.instance];
                    } else {
                        if (d.instance >= static_cast<uint32_t>(fldata::npc::kMaxNpcs)) continue;
                        const fldata::npc::Npc& dn = g_npcWorld.npcs[d.instance];
                        if (!dn.alive || !dn.active) continue;
                        if (d.npcType >= 0 && dn.typeIndex != d.npcType) continue;
                        inst = &r.npcInstances[d.instance];
                    }
                    float dx = inst->center[0] - eye[0], dy = inst->center[1] - eye[1], dz = inst->center[2] - eye[2];
                    float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
                    if (dist - inst->radius > kFarPlane) continue;
                    // Clip-space sphere test against the perspective frustum planes.
                    float cx = vpMat[0] * inst->center[0] + vpMat[4] * inst->center[1] + vpMat[8] * inst->center[2] + vpMat[12];
                    float cy = vpMat[1] * inst->center[0] + vpMat[5] * inst->center[1] + vpMat[9] * inst->center[2] + vpMat[13];
                    float cz = vpMat[2] * inst->center[0] + vpMat[6] * inst->center[1] + vpMat[10] * inst->center[2] + vpMat[14];
                    float cw = vpMat[3] * inst->center[0] + vpMat[7] * inst->center[1] + vpMat[11] * inst->center[2] + vpMat[15];
                    float sx = std::sqrt(vpMat[0] * vpMat[0] + vpMat[4] * vpMat[4] + vpMat[8] * vpMat[8]);
                    float sy = std::sqrt(vpMat[1] * vpMat[1] + vpMat[5] * vpMat[5] + vpMat[9] * vpMat[9]);
                    float sz = std::sqrt(vpMat[2] * vpMat[2] + vpMat[6] * vpMat[6] + vpMat[10] * vpMat[10]);
                    float sw = std::sqrt(vpMat[3] * vpMat[3] + vpMat[7] * vpMat[7] + vpMat[11] * vpMat[11]);
                    float r = inst->radius;
                    if (cw + r * sw < 0.0f) continue;
                    if (cx - r * sx > cw + r * sw || cx + r * sx < -cw - r * sw) continue;
                    if (cy - r * sy > cw + r * sw || cy + r * sy < -cw - r * sw) continue;
                    if (cz - r * sz > cw + r * sw || cz + r * sz < -r * sw) continue;
                }
                const GpuMaterial& m = r.materials[matSlot];
                if (matSlot != boundMaterial) {
                    vkCmdBindDescriptorSets(r.commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                            r.pipelineLayout, 0, 1, &r.textures[m.texture].descriptor,
                                            0, nullptr);
                    boundMaterial = matSlot;
                }
                PushConstants pc{};
                if (d.objectId == 2) {
                    std::memcpy(pc.mvp, starVP, sizeof(pc.mvp));
                    pc.n0[0] = pc.n1[1] = pc.n2[2] = 1.0f;
                } else if (d.objectId == 3 || d.objectId == 4) {
                    float mvp[16];
                    mat4Mul(mvp, vpMat, inst->model);
                    std::memcpy(pc.mvp, mvp, sizeof(pc.mvp));
                    for (int k = 0; k < 3; ++k) {
                        pc.n0[k] = inst->rot[0 * 3 + k];
                        pc.n1[k] = inst->rot[1 * 3 + k];
                        pc.n2[k] = inst->rot[2 * 3 + k];
                    }
                } else if (d.objectId == 5) {
                    const float s = 1.6f;
                    float pm[16] = {
                        s, 0, 0, 0,
                        0, s, 0, 0,
                        0, 0, s, 0,
                        proj->pos.x, proj->pos.y, proj->pos.z, 1.0f};
                    float mvp[16];
                    mat4Mul(mvp, vpMat, pm);
                    std::memcpy(pc.mvp, mvp, sizeof(pc.mvp));
                    pc.n0[0] = pc.n1[1] = pc.n2[2] = 1.0f;
                } else if (d.objectId == 6) {
                    float k = expl->age / (expl->duration > 0.0f ? expl->duration : 1.0f);
                    float s = 12.0f + 78.0f * k;
                    float pm[16] = {
                        s, 0, 0, 0,
                        0, s, 0, 0,
                        0, 0, s, 0,
                        expl->pos.x, expl->pos.y, expl->pos.z, 1.0f};
                    float mvp[16];
                    mat4Mul(mvp, vpMat, pm);
                    std::memcpy(pc.mvp, mvp, sizeof(pc.mvp));
                    pc.n0[0] = pc.n1[1] = pc.n2[2] = 1.0f;
                } else {
                    std::memcpy(pc.mvp, shipMvp, sizeof(pc.mvp));
                    for (int k = 0; k < 3; ++k) {
                        pc.n0[k] = basis[0][k];
                        pc.n1[k] = basis[1][k];
                        pc.n2[k] = basis[2][k];
                    }
                }
                std::memcpy(pc.color, m.color, sizeof(pc.color));
                vkCmdPushConstants(r.commandBuffer, r.pipelineLayout,
                                   VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                   0, sizeof(pc), &pc);
                vkCmdDrawIndexed(r.commandBuffer, d.indexCount, 1, d.firstIndex, 0, 0);
                ++drawnCalls;
                drawnTris += d.indexCount / 3;
            }
        }
        r.drawnCalls = drawnCalls;
        r.drawnTris = drawnTris;
    }

    vkCmdEndRenderPass(r.commandBuffer);
    VkImage sceneSrc = r.sceneSamples != VK_SAMPLE_COUNT_1_BIT ? r.sceneResolveImage : r.sceneColorImage;
    VkImageBlit blit{};
    blit.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    blit.srcSubresource.layerCount = 1;
    blit.srcOffsets[0] = {0, 0, 0};
    blit.srcOffsets[1] = {static_cast<int32_t>(r.sceneExtent.width),
                          static_cast<int32_t>(r.sceneExtent.height), 1};
    blit.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    blit.dstSubresource.layerCount = 1;
    blit.dstOffsets[0] = {0, 0, 0};
    blit.dstOffsets[1] = {static_cast<int32_t>(r.extent.width),
                          static_cast<int32_t>(r.extent.height), 1};
    VkFilter blitFilter = linearBlitSupported(r.physicalDevice, r.format) ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    vkCmdBlitImage(r.commandBuffer, sceneSrc, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                   swapImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, blitFilter);
    VkImageMemoryBarrier dstToPresent{};
    dstToPresent.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    dstToPresent.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    dstToPresent.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    dstToPresent.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    dstToPresent.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    dstToPresent.image = swapImage;
    dstToPresent.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    dstToPresent.subresourceRange.levelCount = 1;
    dstToPresent.subresourceRange.layerCount = 1;
    dstToPresent.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(r.commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &dstToPresent);
    if (!vkOk(vkEndCommandBuffer(r.commandBuffer), "vkEndCommandBuffer")) return false;

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &r.imageAvailable;
    submit.pWaitDstStageMask = &waitStage;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &r.commandBuffer;
    submit.signalSemaphoreCount = 1;
    submit.pSignalSemaphores = &r.renderFinished;
    if (!vkOk(vkQueueSubmit(r.queue, 1, &submit, r.inFlight), "vkQueueSubmit")) return false;
    if (!vkOk(vkWaitForFences(r.device, 1, &r.inFlight, VK_TRUE, UINT64_MAX), "vkWaitForFences")) {
        return false;
    }

    VkPresentInfoKHR present{};
    present.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &r.renderFinished;
    present.swapchainCount = 1;
    present.pSwapchains = &r.swapchain;
    present.pImageIndices = &imageIndex;
    res = vkQueuePresentKHR(r.queue, &present);
    if (res == VK_ERROR_OUT_OF_DATE_KHR) {
        LOGI("vkQueuePresentKHR returned %s, recreating swapchain", vkResultName(res));
        return recreateSwapchain(r);
    }
    if (res != VK_SUBOPTIMAL_KHR && !vkOk(res, "vkQueuePresentKHR")) return false;
    // Keep semaphore reuse safe: present must finish waiting before next frame.
    vkQueueWaitIdle(r.queue);

    g_frameCount.fetch_add(1);
    ++frame;
    if (frame == 1) {
        LOGI("FIRST FRAME presented: extent %ux%u draws=%zu indices=%u textures=%zu modelLoaded=%d objects=%zu instances=%zu materials=%zu",
             r.extent.width, r.extent.height, r.draws.size(), r.indexCount,
             r.textures.size(), r.modelLoaded ? 1 : 0, r.systemObjects.size(),
             r.instances.size(), r.materials.size());
    }
    if (frame == 1 || frame % 120 == 0) {
        LOGI("Presented frame %llu (extent %ux%u)",
             static_cast<unsigned long long>(frame), r.extent.width, r.extent.height);
    }
    return true;
}

static std::string saveFilePath() {
    std::lock_guard<std::mutex> lock(g_pathMutex);
    return g_savePath;
}

// Caller holds g_tradeMutex.
static bool savePlayerStateLocked() {
    std::string path = saveFilePath();
    if (path.empty()) return false;
    std::string data = fldata::trade::serializeSave(g_playerState);
    std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
        out.flush();
        if (!out) return false;
    }
    if (std::rename(tmp.c_str(), path.c_str()) != 0) {
        std::remove(tmp.c_str());
        return false;
    }
    return true;
}

// ---- Faction reputation helpers. "Locked" helpers require g_tradeMutex. ----
static const char* attitudeLabel(fldata::faction::Attitude a) {
    switch (a) {
        case fldata::faction::Attitude::Hostile: return "HOSTILE";
        case fldata::faction::Attitude::Friendly: return "FRIENDLY";
        default: return "NEUTRAL";
    }
}

static float repForLocked(const std::string& factionNick) {
    auto it = g_playerState.reputation.find(factionNick);
    return it == g_playerState.reputation.end() ? 0.0f : it->second;
}

static float priceMultiplierForBaseLocked(const std::string& base) {
    std::string faction = g_factions.baseFactionFor(base);
    return faction.empty() ? 1.0f : g_factions.priceMultiplier(repForLocked(faction));
}

static void applyRepEventLocked(const std::string& factionNick, const char* event) {
    const auto* f = g_factions.find(factionNick);
    if (!f) return;
    const auto before = g_playerState.reputation;
    const float delta = g_factions.applyEvent(g_playerState.reputation, f->nickname, event);
    ++g_repVersion;
    std::string changed;
    for (const auto& entry : g_playerState.reputation) {
        const auto it = before.find(entry.first);
        const float was = it == before.end() ? 0.0f : it->second;
        if (entry.second == was) continue;
        if (!changed.empty()) changed += " ";
        changed += entry.first + ":" + std::to_string(was) + "->" +
                   std::to_string(entry.second);
    }
    LOGI("rep event: faction=%s event=%s delta=%.2f changed=[%s]", f->nickname.c_str(), event,
         delta, changed.c_str());
}

static void applyRepDeltaLocked(const std::string& factionNick, float delta) {
    const auto* f = g_factions.find(factionNick);
    if (!f) return;
    g_factions.applyChange(g_playerState.reputation, f->nickname, delta);
    ++g_repVersion;
}

// Retail Manhattan base nickname; job board offers only live here.
static bool isMissionBoardBase(const std::string& base) {
    return lowerAscii(base) == "li01_08_base";
}

// Caller holds g_tradeMutex.
static void completeMissionLocked(const char* how) {
    auto& m = g_playerState.mission;
    if (!m.active) return;
    g_playerState.credits += m.reward;
    std::ostringstream ss;
    ss << "MISSION COMPLETE: " << m.title << " +$" << m.reward << " (" << how << ")";
    g_missionNotice = ss.str();
    LOGI("mission: completed id=%d title=\"%s\" payout=%lld credits=%lld via=%s",
         m.id, m.title.c_str(), m.reward, g_playerState.credits, how);
    AndroidAudio::play("ui_gain_level");
    std::string missionFaction = m.faction;
    fldata::mission::clearCompleted(m);
    if (!missionFaction.empty()) applyRepEventLocked(missionFaction, "random_mission_success");
    ++g_missionVersion;
}

// Caller holds g_tradeMutex.
static void rebuildMissionOffersLocked(fldata::Vfs* vfs, const Renderer& r,
                                       const std::string& systemNick,
                                       const std::string& boardBase) {
    g_missionOffers.clear();
    if (vfs) {
        std::string moneyText, solarText, err;
        if (vfs->readFile("DATA/RANDOMMISSIONS/diff2money.ini", moneyText, &err) &&
            vfs->readFile("DATA/RANDOMMISSIONS/killablesolars.ini", solarText, &err)) {
            std::vector<fldata::mission::RewardRow> table =
                fldata::mission::parseRewardTable(moneyText);
            std::vector<fldata::mission::KillableSolar> solars =
                fldata::mission::parseKillableSolars(solarText);
            std::vector<std::string> destinations;
            for (const auto& o : r.systemObjects) {
                if (!o.dockable || o.base.empty()) continue;
                std::string b = o.base;
                if (lowerAscii(b) == lowerAscii(boardBase)) continue;
                bool dup = false;
                for (const auto& d : destinations) {
                    if (lowerAscii(d) == lowerAscii(b)) { dup = true; break; }
                }
                if (!dup) destinations.push_back(b);
            }
            g_missionOffers = fldata::mission::generateOffers(
                table, solars, destinations, systemNick, g_playerState.mission.serial, 3);
            std::string boardFaction = g_factions.baseFactionFor(boardBase);
            for (auto& o : g_missionOffers) o.faction = boardFaction;
        }
    }
    if (g_missionOffers.empty()) g_missionNotice = "Job board unavailable: retail mission tables missing";
    ++g_missionVersion;
}

// Caller holds g_tradeMutex. Renames mission-target NPCs so they are identifiable.
static void applyMissionTargetNamesLocked() {
    static const char* kDefaultNames[3] = {"Patrol Alpha", "Patrol Bravo", "Elite One"};
    const auto& m = g_playerState.mission;
    for (int i = 0; i < fldata::npc::kMaxNpcs; ++i) {
        // zoneIndex == -2 marks campaign space ships; never rename them.
        if (g_npcWorld.npcs[i].zoneIndex == -2) continue;
        if (m.active && m.kind != fldata::mission::Courier && i < m.targetCount) {
            std::string want = "TARGET:" + m.targetName;
            if (g_npcWorld.npcs[i].name != want) g_npcWorld.npcs[i].name = want;
        } else if (i < 3 && g_npcWorld.npcs[i].zoneIndex < 0) {
            if (g_npcWorld.npcs[i].name != kDefaultNames[i])
                g_npcWorld.npcs[i].name = kDefaultNames[i];
        }
    }
}

// Caller holds g_tradeMutex.
static void ensureCampaignDataLocked(fldata::Vfs& vfs) {
    if (g_campaignDataLoaded) return;
    fldata::resource::NameResolver names;
    std::string err;
    fldata::campaign::loadMission(vfs, "DATA/MISSIONS/M01A/m01a.ini", names,
                                  g_campaignMission, &err);
    fldata::newgame::loadNewCharacter(vfs, g_newCharacter, &err);
    g_campaignDataLoaded = true;
}

static bool campaignEqualsCI(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    }
    return true;
}

static std::string campaignCueSpec(const fldata::campaign::DialogueCue& cue) {
    if (cue.kind.empty()) return {};
    return cue.kind + ":" + cue.speaker + ":" + std::to_string(cue.titleId) +
           ":" + std::to_string(cue.textId);
}

static bool parseCampaignCueSpec(const std::string& spec,
                                 fldata::campaign::DialogueCue& cue) {
    if (spec.empty()) return false;
    std::size_t p1 = spec.find(':');
    std::size_t p2 = p1 == std::string::npos ? p1 : spec.find(':', p1 + 1);
    std::size_t p3 = p2 == std::string::npos ? p2 : spec.find(':', p2 + 1);
    if (p1 == std::string::npos || p2 == std::string::npos ||
        p3 == std::string::npos)
        return false;
    cue = {};
    cue.kind = spec.substr(0, p1);
    cue.speaker = spec.substr(p1 + 1, p2 - p1 - 1);
    cue.titleId = std::atoi(spec.substr(p2 + 1, p3 - p2 - 1).c_str());
    cue.textId = std::atoi(spec.substr(p3 + 1).c_str());
    return true;
}

static void campaignSyncToPlayerLocked() {
    g_playerState.campaignMission = "M01A";
    g_playerState.campaignStage =
        static_cast<int>(g_campaignInterpreter.openingStage());
    g_playerState.campaignObjective = g_campaignInterpreter.currentObjective();
    g_playerState.campaignActiveTriggers =
        g_campaignInterpreter.serializeActive();
    g_playerState.campaignPendingPopup =
        campaignCueSpec(g_campaignInterpreter.cue());
}

static void campaignInitLocked(fldata::Vfs& vfs, bool freshGame) {
    ensureCampaignDataLocked(vfs);
    if (freshGame) {
        g_campaignInterpreter.init(g_campaignMission, &vfs);
        g_campaignInterpreter.startNewGame(g_newCharacter.base.empty()
                                               ? "Li01_01_Base"
                                               : g_newCharacter.base);
        g_campaignInitialized = true;
        g_campaignDockBase.clear();
        campaignSyncToPlayerLocked();
        return;
    }
    if (!g_campaignInitialized) {
        g_campaignInterpreter.init(g_campaignMission, &vfs);
        g_campaignInitialized = true;
        if (!g_playerState.campaignObjective.empty() ||
            !g_playerState.campaignActiveTriggers.empty() ||
            !g_playerState.campaignPendingPopup.empty()) {
            g_campaignInterpreter.restoreObjective(
                g_playerState.campaignObjective);
            g_campaignInterpreter.restoreActive(
                g_playerState.campaignActiveTriggers);
            fldata::campaign::DialogueCue cue;
            if (parseCampaignCueSpec(g_playerState.campaignPendingPopup, cue)) {
                g_campaignInterpreter.restoreCue(cue);
            }
        } else if (g_playerState.campaignStage > 0) {
            g_campaignInterpreter.restoreObjective(
                fldata::campaign::openingObjective(
                    static_cast<unsigned>(g_playerState.campaignStage))
                    .nickname);
        } else {
            g_campaignInterpreter.startNewGame(
                g_newCharacter.base.empty() ? "Li01_01_Base"
                                            : g_newCharacter.base);
        }
    }
}

static void campaignSaveLocked() {
    campaignSyncToPlayerLocked();
    savePlayerStateLocked();
}

// Caller holds g_tradeMutex.
static void resetNewGameLocked(fldata::Vfs& vfs, const std::string& notice) {
    ensureCampaignDataLocked(vfs);
    int credits = fldata::trade::loadStartingCredits(vfs);
    // newcharacter.ini carries the new-game package money; fallback only if data is missing.
    if (credits <= 0) credits = 2000;
    if (g_newCharacter.money > 0) credits = g_newCharacter.money;
    g_playerState = fldata::trade::PlayerState{};
    const std::string initBase =
        g_newCharacter.base.empty() ? "Li01_01_Base" : g_newCharacter.base;
    if (!g_newCharacter.ship.empty()) g_playerState.shipNick = g_newCharacter.ship;
    g_campaignInterpreter.init(g_campaignMission, &vfs);
    g_campaignInterpreter.startNewGame(initBase);
    g_campaignInitialized = true;
    g_campaignDockBase.clear();
    campaignSyncToPlayerLocked();
    g_playerState.credits = credits;
    g_playerState.system = "Li01";
    g_playerState.docked = true;
    g_playerState.station = initBase;
    g_playerState.homeSystem = "Li01";
    g_playerState.homeStation = initBase;
    g_playerState.reputation = g_factions.startingReputation();
    g_cargoCapacity = fldata::trade::loadCargoCapacity(
        vfs, g_playerState.shipNick.empty() ? "bw_fighter"
                                            : g_playerState.shipNick);
    if (g_cargoCapacity <= 0) g_cargoCapacity = 20;
    g_tradeNotice = notice;
    g_repNotice.clear();
    g_barNotice.clear();
    g_dockedBase.clear();
    ++g_repVersion;
}

// Caller holds g_tradeMutex. Returns false for missing or corrupt saves.
static bool loadTradeStateFromDiskLocked(fldata::Vfs& vfs) {
    g_cargoCapacity = fldata::trade::loadCargoCapacity(vfs, "bw_fighter");
    std::string path = saveFilePath();
    if (!path.empty()) {
        std::ifstream in(path, std::ios::binary);
        if (in) {
            std::ostringstream ss;
            ss << in.rdbuf();
            fldata::trade::PlayerState loaded;
            if (fldata::trade::parseSave(ss.str(), loaded)) {
                if (loaded.shipNick.empty()) loaded.shipNick = "bw_fighter";
                int cap = fldata::trade::loadCargoCapacity(vfs, loaded.shipNick);
                if (cap <= 0) cap = fldata::trade::loadCargoCapacity(vfs, "bw_fighter");
                if (cap > 0 && fldata::trade::cargoUsed(loaded) <= cap) {
                    g_playerState = loaded;
                    if (g_playerState.reputation.empty())
                        g_playerState.reputation = g_factions.startingReputation();
                    g_cargoCapacity = cap;
                    g_tradeNotice.clear();
                    g_barNotice.clear();
                    ++g_repVersion;
                    return true;
                }
            }
            std::string backup = path + ".corrupt";
            std::rename(path.c_str(), backup.c_str());
            LOGI("save: corrupt save rejected (backup %s), starting new game", backup.c_str());
            resetNewGameLocked(vfs, "Save corrupted - started new game");
            return true;
        }
    }
    resetNewGameLocked(vfs, "");
    return true;
}

// Places a respawn point outside a docked base, facing it.
static bool findHomeSpawn(const Renderer& r, const std::string& baseNick, float outPos[3],
                          float& outYaw) {
    if (baseNick.empty()) return false;
    for (const auto& o : r.systemObjects) {
        const std::string& nick = o.base.empty() ? o.nickname : o.base;
        if (nick != baseNick) continue;
        float dx = o.pos[0], dy = o.pos[1], dz = o.pos[2];
        float len = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (len < 1.0f) {
            dx = 0.0f;
            dy = 0.0f;
            dz = 1.0f;
            len = 1.0f;
        }
        dx /= len;
        dy /= len;
        dz /= len;
        const float dist = o.radius + 900.0f;
        outPos[0] = o.pos[0] + dx * dist;
        outPos[1] = o.pos[1] + dy * dist;
        outPos[2] = o.pos[2] + dz * dist;
        outYaw = std::atan2(-dx, dz);
        return true;
    }
    return false;
}

// Called once after the initial loadScene; restores station/space state.
static void applySavedPlayerState(const Renderer& r) {
    fldata::trade::PlayerState saved;
    {
        std::lock_guard<std::mutex> lock(g_tradeMutex);
        saved = g_playerState;
    }
    int stationIdx = -1;
    if (saved.docked) {
        for (int i = 0; i < static_cast<int>(r.systemObjects.size()); ++i) {
            if (r.systemObjects[i].base == saved.station) {
                stationIdx = i;
                break;
            }
        }
    }
    std::lock_guard<std::mutex> lock(g_flightMutex);
    if (saved.docked && stationIdx >= 0) {
        const auto& o = r.systemObjects[stationIdx];
        g_dock = fldata::docking::State{};
        g_dock.phase = fldata::docking::Phase::Docked;
        g_dock.targetIndex = stationIdx;
        g_dock.dockedIndex = stationIdx;
        g_targetIndex = stationIdx;
        for (int a = 0; a < 3; ++a) g_flight.pos[a] = o.pos[a];
        g_flight.yaw = 0.0f;
        g_flight.pitch = 0.0f;
    } else {
        for (int a = 0; a < 3; ++a) g_flight.pos[a] = saved.pos[a];
        g_flight.yaw = saved.yaw;
        g_flight.pitch = saved.pitch;
    }
    g_flight.roll = 0.0f;
    g_flight.speed = 0.0f;
    {
        float homePos[3] = {0.0f, 300.0f, 2400.0f};
        float homeYaw = 0.0f;
        if (findHomeSpawn(r, saved.homeStation, homePos, homeYaw)) {
            for (int a = 0; a < 3; ++a) g_homeSpawnPos[a] = homePos[a];
            g_homeSpawnYaw = homeYaw;
        }
    }
    g_npcWorld.playerDeaths = std::max(0, saved.deaths);
    if (saved.hull > 0.0f) {
        g_npcWorld.playerHull = std::min(saved.hull, g_npcWorld.playerMaxHull);
    }
    if (saved.shield >= 0.0f) {
        g_npcWorld.playerShield = std::min(saved.shield, g_npcWorld.playerMaxShield);
    }
}

static std::string virtualDataPath(std::string rel) {
    for (char& c : rel) {
        if (c == '\\') c = '/';
    }
    return "DATA/" + rel;
}

// Applies saved ship/gun/shield choices to the player catalog before a scene
// load. Empty gun/shield keeps the stock loadout resolved from loadouts.ini.
static bool applyLoadoutStateLocked(fldata::Vfs& vfs, std::string* modelPath,
                                    std::string* matPath) {
    std::string err;
    const std::string shipNick = g_playerState.shipNick.empty() ? "bw_fighter" : g_playerState.shipNick;
    fldata::dealer::ShipOffer ship;
    bool shipOk = fldata::dealer::loadShipByNick(vfs, shipNick, ship, &err);
    if (shipOk) {
        g_npcCatalog.player.nickname = ship.shipNick;
        g_npcCatalog.player.hitPts = ship.maxHull;
        g_npcCatalog.player.modelPath = ship.modelPath;
        g_npcCatalog.player.materialLibraries = {ship.materialLib};
        g_cargoCapacity = ship.holdSize;
        if (modelPath) *modelPath = virtualDataPath(ship.modelPath);
        if (matPath) *matPath = virtualDataPath(ship.materialLib);
    } else {
        LOGI("dealer: ship '%s' unresolved (%s); keeping stock hull", shipNick.c_str(),
             err.c_str());
    }
    bool gunOk = false;
    if (!g_playerState.gunNick.empty()) {
        fldata::dealer::EquipOffer gun;
        if (fldata::dealer::loadGunByNick(vfs, g_playerState.gunNick, gun, &err)) {
            g_npcCatalog.player.weapon = gun.gun;
            gunOk = true;
        } else {
            LOGI("dealer: gun '%s' unresolved (%s)", g_playerState.gunNick.c_str(), err.c_str());
        }
    }
    if (!gunOk && g_stockCaptured) {
        g_npcCatalog.player.weapon = g_stockWeapon;
        g_npcCatalog.player.gunCount = g_stockGunCount;
    }
    bool shieldOk = false;
    if (!g_playerState.shieldNick.empty()) {
        fldata::dealer::EquipOffer shield;
        if (fldata::dealer::loadShieldByNick(vfs, g_playerState.shieldNick, shield, &err)) {
            if (shield.shield.maxCapacity > 0.0f) {
                g_npcCatalog.player.shield = shield.shield;
                shieldOk = true;
            }
        } else {
            LOGI("dealer: shield '%s' unresolved (%s)", g_playerState.shieldNick.c_str(),
                 err.c_str());
        }
    }
    if (!shieldOk) {
        if (shipNick != "bw_fighter") {
            fldata::npc::ShieldSpec stockShield;
            if (fldata::dealer::loadShipStockShield(vfs, shipNick, stockShield)) {
                g_npcCatalog.player.shield = stockShield;
            }
        } else if (!g_playerState.shieldNick.empty() && g_stockCaptured) {
            g_npcCatalog.player.shield = g_stockShield;
        }
    }
    g_npcWorld.playerMaxHull = g_npcCatalog.player.hitPts;
    g_npcWorld.playerHull = g_npcWorld.playerMaxHull;
    g_npcWorld.playerMaxShield = g_npcCatalog.player.shield.maxCapacity;
    g_npcWorld.playerShield = g_npcWorld.playerMaxShield;
    g_npcWorld.playerWeapon = g_npcCatalog.player.weapon;
    g_npcWorld.playerGuns = std::max(1, g_npcCatalog.player.gunCount);
    return shipOk;
}

static void processDealerActionLocked(fldata::Vfs& vfs, bool docked, const std::string& base) {
    if (g_pendingDealerAction == 0) return;
    const int action = g_pendingDealerAction;
    const int idx = g_pendingDealerIndex;
    g_pendingDealerAction = 0;
    g_pendingDealerIndex = -1;
    if (!docked) {
        g_dealerNotice = "Dock at a base to use the dealer";
        ++g_dealerVersion;
        return;
    }
    bool dirty = false;
    const float pm = priceMultiplierForBaseLocked(base);
    if (action == 1) {
        if (idx < 0 || idx >= static_cast<int>(g_shipOffers.size())) {
            g_dealerNotice = "Ship dealer data unavailable";
        } else {
            const auto& o = g_shipOffers[idx];
            const int tradeIn =
                fldata::dealer::shipTradeInValue(
                    fldata::dealer::loadShipHullPrice(vfs, g_playerState.shipNick, 0));
            const int listPrice = static_cast<int>(std::llround(o.price * pm));
            const int cost = fldata::dealer::shipPurchaseCost(listPrice, tradeIn);
            if (g_playerState.credits < cost) {
                g_dealerNotice = "Not enough credits for " + o.shipNick;
            } else if (fldata::trade::cargoUsed(g_playerState) > o.holdSize) {
                g_dealerNotice = "Cargo exceeds new ship hold";
            } else {
                g_playerState.credits -= cost;
                g_playerState.shipNick = o.shipNick;
                // Buying a ship replaces the old hull and mounted equipment with the package loadout.
                g_playerState.gunNick.clear();
                g_playerState.shieldNick = o.shieldNick;
                g_npcCatalog.player.nickname = o.shipNick;
                g_npcCatalog.player.hitPts = o.maxHull;
                g_npcCatalog.player.modelPath = o.modelPath;
                g_npcCatalog.player.materialLibraries = {o.materialLib};
                g_cargoCapacity = o.holdSize;
                if (g_stockCaptured) {
                    g_npcCatalog.player.weapon = g_stockWeapon;
                    g_npcCatalog.player.gunCount = g_stockGunCount;
                }
                if (!o.shieldNick.empty() && o.shield.maxCapacity > 0.0f) {
                    g_npcCatalog.player.shield = o.shield;
                } else {
                    fldata::npc::ShieldSpec stockShield;
                    if (fldata::dealer::loadShipStockShield(vfs, o.shipNick, stockShield)) {
                        g_npcCatalog.player.shield = stockShield;
                    }
                }
                const float maxHull = o.maxHull;
                const float maxShield = g_npcCatalog.player.shield.maxCapacity;
                g_npcWorld.playerMaxHull = maxHull;
                g_npcWorld.playerHull = maxHull;
                g_npcWorld.playerMaxShield = maxShield;
                g_npcWorld.playerShield = maxShield;
                g_npcWorld.playerWeapon = g_npcCatalog.player.weapon;
                g_npcWorld.playerGuns = std::max(1, g_npcCatalog.player.gunCount);
                g_playerState.hull = maxHull;
                g_playerState.shield = maxShield;
                g_shipReloadModelPath = virtualDataPath(o.modelPath);
                g_shipReloadMaterialPath = virtualDataPath(o.materialLib);
                g_shipReloadRequested = true;
                g_shipTradeInValue =
                    fldata::dealer::shipTradeInValue(
                        fldata::dealer::loadShipHullPrice(vfs, o.shipNick, 0));
                g_shipStockShieldNick = o.shieldNick;
                std::ostringstream ss;
                ss << "Bought " << o.shipNick << " (-$" << cost << ", list $" << listPrice
                   << ", trade-in $" << tradeIn << ") hull " << o.maxHull << " hold "
                   << o.holdSize;
                g_dealerNotice = ss.str();
                dirty = true;
                LOGI("dealer: %s base=%s", g_dealerNotice.c_str(), base.c_str());
            }
        }
    } else if (action == 2) {
        if (idx < 0 || idx >= static_cast<int>(g_equipOffers.size())) {
            g_dealerNotice = "Equipment dealer data unavailable";
        } else {
            const auto& o = g_equipOffers[idx];
            const int price = static_cast<int>(std::llround(o.price * pm));
            if (g_playerState.credits < price) {
                g_dealerNotice = "Not enough credits for " + o.nickname;
            } else {
                g_playerState.credits -= price;
                std::ostringstream ss;
                if (o.kind == fldata::dealer::EquipOffer::Kind::Gun) {
                    g_playerState.gunNick = o.nickname;
                    g_npcCatalog.player.weapon = o.gun;
                    g_npcCatalog.player.gunCount = std::max(1, g_npcWorld.playerGuns);
                    g_npcWorld.playerGuns = g_npcCatalog.player.gunCount;
                    g_npcWorld.playerWeapon = o.gun;
                    ss << "Mounted " << o.nickname << " (-$" << price << ") dmg "
                       << o.gun.damage << " refire " << o.gun.refireDelay << " x"
                       << g_npcWorld.playerGuns;
                } else {
                    g_playerState.shieldNick = o.nickname;
                    g_npcCatalog.player.shield = o.shield;
                    g_npcWorld.playerMaxShield = o.shield.maxCapacity;
                    g_npcWorld.playerShield = o.shield.maxCapacity;
                    g_playerState.shield = o.shield.maxCapacity;
                    ss << "Mounted " << o.nickname << " (-$" << price << ") shield "
                       << o.shield.maxCapacity << " regen " << o.shield.regenRate;
                }
                g_dealerNotice = ss.str();
                dirty = true;
                LOGI("dealer: %s base=%s", g_dealerNotice.c_str(), base.c_str());
            }
        }
    } else if (action == 3) {
        const float missingHull = std::max(0.0f, g_npcWorld.playerMaxHull - g_npcWorld.playerHull);
        const float missingShield =
            std::max(0.0f, g_npcWorld.playerMaxShield - g_npcWorld.playerShield);
        if (missingHull + missingShield <= 0.5f) {
            g_dealerNotice = "No damage to repair";
        } else {
            const int kits = fldata::dealer::repairKitCount(missingHull, missingShield);
            const int kitPrice = static_cast<int>(std::llround(g_repairKitPrice * pm));
            const int cost = kits * kitPrice;
            if (g_playerState.credits < cost) {
                g_dealerNotice = "Repair costs $" + std::to_string(cost) + ": not enough credits";
            } else {
                g_playerState.credits -= cost;
                g_npcWorld.playerHull = g_npcWorld.playerMaxHull;
                g_npcWorld.playerShield = g_npcWorld.playerMaxShield;
                g_playerState.hull = g_npcWorld.playerMaxHull;
                g_playerState.shield = g_npcWorld.playerMaxShield;
                g_dealerNotice = "Repaired " + std::to_string(kits) + " kits (-$" +
                                 std::to_string(cost) + ")";
                dirty = true;
                LOGI("dealer: %s base=%s", g_dealerNotice.c_str(), base.c_str());
            }
        }
    } else if (action == 4 || action == 5) {
        const bool sellingGun = action == 4;
        const std::string nick =
            sellingGun ? g_playerState.gunNick : g_playerState.shieldNick;
        if (nick.empty()) {
            g_dealerNotice = sellingGun ? "No mounted gun to sell" : "No mounted shield to sell";
        } else {
            const fldata::dealer::EquipOffer* offer = nullptr;
            for (const auto& o : g_equipOffers) {
                const bool kindMatch =
                    sellingGun ? o.kind == fldata::dealer::EquipOffer::Kind::Gun
                               : o.kind == fldata::dealer::EquipOffer::Kind::Shield;
                if (kindMatch && lowerAscii(o.nickname) == lowerAscii(nick)) {
                    offer = &o;
                    break;
                }
            }
            if (!offer) {
                g_dealerNotice = "No buyer for " + nick + " at this base";
            } else if (!sellingGun) {
                fldata::npc::ShieldSpec stockShield = g_stockShield;
                if (g_playerState.shipNick != "bw_fighter" || !g_stockCaptured) {
                    if (!fldata::dealer::loadShipStockShield(vfs, g_playerState.shipNick,
                                                             stockShield)) {
                        stockShield = g_stockShield;
                    }
                }
                if (lowerAscii(stockShield.nickname) == lowerAscii(nick)) {
                    g_dealerNotice = "Cannot sell stock shield " + nick;
                } else {
                    const int sell = fldata::dealer::equipSellValue(offer->price);
                    g_playerState.credits += sell;
                    g_playerState.shieldNick = stockShield.nickname;
                    g_npcCatalog.player.shield = stockShield;
                    g_npcWorld.playerMaxShield = stockShield.maxCapacity;
                    g_npcWorld.playerShield =
                        std::min(g_npcWorld.playerShield, g_npcWorld.playerMaxShield);
                    g_playerState.shield = g_npcWorld.playerShield;
                    g_dealerNotice = "Sold " + nick + " (+$" + std::to_string(sell) +
                                     ") stock shield " + stockShield.nickname;
                    dirty = true;
                    LOGI("dealer: %s base=%s", g_dealerNotice.c_str(), base.c_str());
                }
            } else {
                const int sell = fldata::dealer::equipSellValue(offer->price);
                g_playerState.credits += sell;
                g_playerState.gunNick.clear();
                if (g_stockCaptured) {
                    g_npcCatalog.player.weapon = g_stockWeapon;
                    g_npcCatalog.player.gunCount = g_stockGunCount;
                }
                g_npcWorld.playerWeapon = g_npcCatalog.player.weapon;
                g_npcWorld.playerGuns = std::max(1, g_npcCatalog.player.gunCount);
                g_dealerNotice = "Sold " + nick + " (+$" + std::to_string(sell) +
                                 ") stock gun " + g_npcWorld.playerWeapon.nickname;
                dirty = true;
                LOGI("dealer: %s base=%s", g_dealerNotice.c_str(), base.c_str());
            }
        }
    }
    if (dirty) savePlayerStateLocked();
    ++g_dealerVersion;
}


// ---- M01A first space chapter runtime -------------------------------------
// Mission ships live in reserved NPC slots (zoneIndex == -2) so the ambient
// spawner and job-board target renamer do not touch them.
static int campaignMissionSlot() {
    for (int i = 0; i < fldata::npc::kMaxNpcs; ++i)
        if (!g_npcWorld.npcs[i].active) return i;
    for (int i = 0; i < fldata::npc::kMaxNpcs; ++i)
        if (g_npcWorld.npcs[i].active && g_npcWorld.npcs[i].zoneIndex >= 0) return i;
    for (int i = 0; i < fldata::npc::kMaxNpcs; ++i)
        if (g_npcWorld.npcs[i].active && g_npcWorld.npcs[i].zoneIndex == -1) return i;
    return -1;
}

static void resetMissionNpcStats(fldata::npc::Npc& n, const fldata::campaign::SpaceShip& sp) {
    int t = std::max(0, std::min(3, sp.modelType));
    while (t > 0 && g_npcCatalog.npcTypes[t].nickname.empty()) --t;
    n.typeIndex = t;
    const auto& spec = g_npcCatalog.npcTypes[t];
    float maxHull = std::max(1.0f, spec.hitPts);
    float maxShield = spec.shield.maxCapacity;
    if (sp.invulnerable) {
        maxHull = 1.0e9f;
        maxShield = 1.0e9f;
    }
    n.maxHull = maxHull;
    n.hull = maxHull;
    n.maxShield = maxShield;
    n.shield = maxShield;
}

static void syncCampaignMissionNpcsLocked(const float ppos[3], const float fwd[3]) {
    for (const auto& sp : g_campaignInterpreter.spaceShips()) {
        if (!sp.spawned) continue;
        int idx = -1;
        for (int i = 0; i < fldata::npc::kMaxNpcs; ++i) {
            const auto& n = g_npcWorld.npcs[i];
            if (n.active && n.zoneIndex == -2 && n.name == sp.nickname) {
                idx = i;
                break;
            }
        }
        if (!sp.alive) {
            if (idx >= 0) {
                auto& n = g_npcWorld.npcs[idx];
                n.active = false;
                n.alive = false;
                n.hull = 0.0f;
                n.shield = 0.0f;
            }
            continue;
        }
        if (idx < 0) {
            idx = campaignMissionSlot();
            if (idx < 0) continue;
            auto& n = g_npcWorld.npcs[idx];
            n = fldata::npc::Npc{};
            n.active = true;
            n.alive = true;
            n.zoneIndex = -2;
            n.encounter = "m01a";
            n.behavior = "mission";
            n.name = sp.nickname;
            n.respawnDelay = 1.0e9f;
            n.respawnTimer = 0.0f;
            resetMissionNpcStats(n, sp);
        }
        auto& n = g_npcWorld.npcs[idx];
        n.name = sp.nickname;
        n.faction = sp.affiliation;
        n.hostile = sp.hostile;
        n.pos = {sp.x, sp.y, sp.z};
        n.routeLen = 0;
        n.speed = 0.0f;
        float dx = ppos[0] - sp.x;
        float dy = ppos[1] - sp.y;
        float dz = ppos[2] - sp.z;
        float d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (sp.followPlayer && sp.hostile == false) {
            n.forward = {fwd[0], fwd[1], fwd[2]};
        } else if (d > 0.01f) {
            n.forward = {dx / d, dy / d, dz / d};
        }
        bool isInv = n.maxHull > 5.0e8f;
        if (isInv != sp.invulnerable) resetMissionNpcStats(n, sp);
    }
    // Remove mission NPCs whose campaign ship is no longer spawned.
    for (int i = 0; i < fldata::npc::kMaxNpcs; ++i) {
        auto& n = g_npcWorld.npcs[i];
        if (!n.active || n.zoneIndex != -2) continue;
        bool found = false;
        for (const auto& sp : g_campaignInterpreter.spaceShips()) {
            if (sp.spawned && sp.alive && sp.nickname == n.name) { found = true; break; }
        }
        if (!found) {
            n.active = false;
            n.alive = false;
            n.hull = 0.0f;
            n.shield = 0.0f;
        }
    }
}

// Caller holds g_tradeMutex. Returns true when campaign state should autosave.
static bool campaignSpaceTickLocked(const Renderer& r, const std::string& systemNick,
                                    const float pos[3], float yaw, float pitch,
                                    bool freeFlight) {
    if (!g_campaignInterpreter.spaceArmed() && !g_campaignInterpreter.spaceActive())
        return false;
    bool dirty = false;
    if (g_campaignInterpreter.spaceArmed() && freeFlight && !g_campaignInterpreter.spaceActive() &&
        campaignEqualsCI(systemNick, "Li01")) {
        bool fired = g_campaignInterpreter.dispatch("SpaceEnter");
        LOGI("campaign m01a: SpaceEnter fired=%d objective=%s active=%zu", fired ? 1 : 0,
             g_campaignInterpreter.currentObjective().c_str(),
             g_campaignInterpreter.activeTriggers().size());
        dirty |= fired;
    }
    static auto lastTick = std::chrono::steady_clock::now();
    auto now = std::chrono::steady_clock::now();
    float dt = std::chrono::duration<float>(now - lastTick).count();
    lastTick = now;
    if (!g_campaignInterpreter.spaceActive()) return dirty;
    if (freeFlight && campaignEqualsCI(systemNick, "Li01")) {
        dt = std::max(0.0f, std::min(dt, 0.1f));
        g_campaignInterpreter.setPlayerSpacePos(pos[0], pos[1], pos[2]);
        for (const auto& o : r.systemObjects)
            g_campaignInterpreter.setSpaceObjectPos(o.nickname, o.pos[0], o.pos[1], o.pos[2]);
        int followIdx = 0;
        for (const auto& sp : g_campaignInterpreter.spaceShips()) {
            if (!sp.spawned || !sp.alive || !sp.followPlayer) continue;
            float ox = pos[0] - 140.0f - 70.0f * followIdx;
            float oy = pos[1] + (followIdx % 2 ? 35.0f : -25.0f);
            float oz = pos[2] + 110.0f + 55.0f * followIdx;
            g_campaignInterpreter.setSpaceShipPos(sp.nickname, ox, oy, oz);
            ++followIdx;
        }
        g_campaignInterpreter.tickSpace(dt);
        float tx = 0.0f, ty = 0.0f, tz = 0.0f;
        if (g_campaignInterpreter.takeSpaceTeleport(tx, ty, tz)) {
            g_campaignTeleportX.store(tx);
            g_campaignTeleportY.store(ty);
            g_campaignTeleportZ.store(tz);
            g_campaignTeleportReady.store(true);
            LOGI("campaign m01a: teleport player %.0f %.0f %.0f objective=%s", tx, ty, tz,
                 g_campaignInterpreter.currentObjective().c_str());
            dirty = true;
        }
        if (g_campaignInterpreter.spaceCheckpointPending()) {
            LOGI("campaign m01a: scripted save checkpoint objective=%s",
                 g_campaignInterpreter.currentObjective().c_str());
            dirty = true;
        }
        fldata::flight::State fst;
        fst.yaw = yaw; fst.pitch = pitch;
        float fwd[3];
        fldata::flight::forward(fst, fwd);
        syncCampaignMissionNpcsLocked(pos, fwd);
    }
    static std::string lastObj, lastComm;
    std::string obj = g_campaignInterpreter.currentObjective();
    if (obj != lastObj) {
        std::string label = g_campaignInterpreter.objectiveText(g_nameResolver);
        LOGI("campaign m01a: objective=%s text=\"%s\"", obj.c_str(), label.c_str());
        lastObj = obj;
        dirty = true;
    }
    std::string comm;
    if (const auto* c = g_campaignInterpreter.currentComm())
        comm = c->speaker + ":" + c->message;
    if (comm != lastComm) {
        LOGI("campaign m01a: comm=\"%s\"", comm.c_str());
        lastComm = comm;
    }
    if (g_campaignInterpreter.missionFailed())
        LOGI("campaign m01a: mission failed");
    return dirty;
}

// Runs on the render thread each frame: loads the docked base's market and
// autosaves on dock/launch transitions and every ~5 s while flying.
static void syncTradeState(Renderer& r, const std::string& systemNick, fldata::Vfs* vfs,
                           bool forceSave) {
    fldata::docking::State dockSnap;
    float pos[3], yaw, pitch, hull, shield;
    {
        std::lock_guard<std::mutex> lock(g_flightMutex);
        dockSnap = g_dock;
        for (int a = 0; a < 3; ++a) pos[a] = g_flight.pos[a];
        yaw = g_flight.yaw;
        pitch = g_flight.pitch;
        hull = g_npcWorld.playerHull;
        shield = g_npcWorld.playerShield;
        if (g_npcWorld.playerDead) {
            hull = g_npcWorld.playerMaxHull;
            shield = g_npcWorld.playerMaxShield;
        }
    }
    static bool prevDocked = false;
    static int prevStationIdx = -1;
    bool docked = dockSnap.phase == fldata::docking::Phase::Docked && dockSnap.dockedIndex >= 0 &&
                  dockSnap.dockedIndex < static_cast<int>(r.systemObjects.size());
    std::string base;
    if (docked) {
        base = r.systemObjects[dockSnap.dockedIndex].base;
        if (base.empty()) base = r.systemObjects[dockSnap.dockedIndex].nickname;
    }
    bool changed = docked != prevDocked || (docked && dockSnap.dockedIndex != prevStationIdx);
    AndroidAudio::updateScene(docked, base, systemNick, g_inputThrottle.load());
    std::lock_guard<std::mutex> lock(g_tradeMutex);
    g_playerState.system = systemNick;
    for (int a = 0; a < 3; ++a) g_playerState.pos[a] = pos[a];
    g_playerState.yaw = yaw;
    g_playerState.pitch = pitch;
    g_playerState.hull = hull;
    g_playerState.shield = shield;
    g_dockedBase = docked ? base : "";
    if (!docked) g_barNotice.clear();
    if (docked) {
        g_playerState.docked = true;
        g_playerState.station = base;
        if (!base.empty() &&
            (g_playerState.homeSystem != systemNick || g_playerState.homeStation != base)) {
            g_playerState.homeSystem = systemNick;
            g_playerState.homeStation = base;
            changed = true;
        }
        {
            float homePos[3];
            float homeYaw = 0.0f;
            if (findHomeSpawn(r, base, homePos, homeYaw)) {
                for (int a = 0; a < 3; ++a) g_homeSpawnPos[a] = homePos[a];
                g_homeSpawnYaw = homeYaw;
            }
        }
        if (changed) {
            g_barNotice.clear();
            std::vector<fldata::trade::Commodity> market;
            std::string err;
            if (vfs && !base.empty() &&
                fldata::trade::loadMarket(*vfs, base, market, &err) && !market.empty()) {
                g_market = std::move(market);
                g_marketBase = base;
                g_tradeNotice.clear();
            } else {
                g_market.clear();
                g_marketBase = base;
                g_tradeNotice = "No commodity market data for " + base;
            }
            ++g_marketVersion;
            g_shipOffers.clear();
            g_equipOffers.clear();
            g_dealerBase = base;
            g_dealerNotice.clear();
            if (vfs && !base.empty()) {
                std::string derr;
                fldata::dealer::loadShipOffers(*vfs, base, g_shipOffers, &derr);
                // Manhattan (Li01_08_base) has no ship rows in market_ships.ini;
                // its ship dealer rows live under the system's capital Li01_01_base.
                if (g_shipOffers.empty() && lowerAscii(base) == "li01_08_base") {
                    std::vector<fldata::dealer::ShipOffer> fallback;
                    if (fldata::dealer::loadShipOffers(*vfs, "Li01_01_base", fallback, &derr)) {
                        g_shipOffers = std::move(fallback);
                    }
                }
                fldata::dealer::loadEquipOffers(*vfs, base, g_equipOffers, &derr);
                g_repairKitPrice = fldata::dealer::loadRepairKitPrice(*vfs, 200);
                g_shipTradeInValue = fldata::dealer::shipTradeInValue(
                    fldata::dealer::loadShipHullPrice(*vfs, g_playerState.shipNick, 0));
                fldata::npc::ShieldSpec stockShield = g_stockShield;
                if (g_playerState.shipNick != "bw_fighter" || !g_stockCaptured) {
                    fldata::dealer::loadShipStockShield(*vfs, g_playerState.shipNick, stockShield);
                }
                g_shipStockShieldNick = stockShield.nickname;
            }
            ++g_dealerVersion;
            g_barNpcs.clear();
            g_barBase = base;
            ++g_barVisits[base];
            if (vfs && !base.empty()) {
                std::string berr;
                fldata::bar::loadBarNpcs(*vfs, base, g_nameResolver, g_barVisits[base],
                                         g_barNpcs, &berr);
                if (!berr.empty()) LOGE("bar: %s", berr.c_str());
                LOGI("bar: base=%s visit=%u npcs=%zu", base.c_str(), g_barVisits[base],
                     g_barNpcs.size());
            }
            ++g_barVersion;
        }
    } else {
        g_playerState.docked = false;
        g_playerState.station.clear();
        if (!g_market.empty() || prevDocked) {
            g_market.clear();
            g_marketBase.clear();
            ++g_marketVersion;
        }
        if (!g_shipOffers.empty() || !g_equipOffers.empty() || !g_dealerBase.empty()) {
            g_shipOffers.clear();
            g_equipOffers.clear();
            g_dealerBase.clear();
            ++g_dealerVersion;
        }
        if (!g_barNpcs.empty() || !g_barBase.empty()) {
            g_barNpcs.clear();
            g_barBase.clear();
            ++g_barVersion;
        }
    }
    bool missionDirty = false;
    bool campaignDirty = false;
    if (vfs) {
        campaignInitLocked(*vfs, false);
        if (prevDocked && !docked && !g_campaignDockBase.empty()) {
            campaignDirty |= g_campaignInterpreter.dispatch(
                "BaseExit", g_campaignDockBase);
            g_campaignDockBase.clear();
            LOGI("campaign: BaseExit -> objective=%s",
                 g_campaignInterpreter.currentObjective().c_str());
        }
        if (docked && (g_campaignDockBase.empty() ||
                       !campaignEqualsCI(base, g_campaignDockBase))) {
            campaignDirty |= g_campaignInterpreter.dispatch("BaseEnter", base);
            LOGI("campaign: BaseEnter %s -> objective=%s cue=%s", base.c_str(),
                 g_campaignInterpreter.currentObjective().c_str(),
                 g_campaignInterpreter.cue().kind.c_str());
            g_campaignDockBase = base;
        }
        if (docked && campaignEqualsCI(base, "Li01_01_Base") &&
            campaignEqualsCI(g_campaignInterpreter.currentObjective(), "mlog_job") &&
            !g_campaignInterpreter.hasCue()) {
            campaignDirty |= g_campaignInterpreter.dispatch("LocEnter", "Bar",
                                                            base);
            LOGI("campaign: LocEnter Bar -> objective=%s cue=%s",
                 g_campaignInterpreter.currentObjective().c_str(),
                 g_campaignInterpreter.cue().kind.c_str());
        }
        campaignDirty |= campaignSpaceTickLocked(
            r, systemNick, pos, yaw, pitch,
            dockSnap.phase == fldata::docking::Phase::Free);
        campaignSyncToPlayerLocked();
    }
    // Combat kills reported by the NPC event loop since the previous frame.
    std::vector<std::string> kills;
    kills.swap(g_recentKills);
    for (const std::string& victim : kills) {
        if (g_campaignInterpreter.spaceActive()) {
            g_campaignInterpreter.reportShipDestroyed(victim);
            campaignDirty = true;
        }
        if (!g_playerState.mission.active) continue;
        if (fldata::mission::reportKill(g_playerState.mission, victim)) {
            LOGI("mission: kill target=%s progress=%d/%d", victim.c_str(),
                 g_playerState.mission.progress, g_playerState.mission.targetCount);
            if (fldata::mission::isComplete(g_playerState.mission)) {
                completeMissionLocked("combat");
                missionDirty = true;
            }
        }
    }
    // Courier mission completes on docking at the destination base.
    if (g_playerState.mission.active && g_playerState.mission.kind == fldata::mission::Courier &&
        docked && fldata::mission::arriveAtBase(g_playerState.mission, base) &&
        fldata::mission::isComplete(g_playerState.mission)) {
        completeMissionLocked("docking");
        missionDirty = true;
    }
    // Job-board accept/abandon requests from the UI.
    if (g_pendingMissionAction >= 0) {
        int action = g_pendingMissionAction;
        int idx = g_pendingMissionOffer;
        g_pendingMissionAction = -1;
        g_pendingMissionOffer = -1;
        if (docked && isMissionBoardBase(base) && action == 0 && !g_playerState.mission.active &&
            idx >= 0 && idx < static_cast<int>(g_missionOffers.size())) {
            if (fldata::mission::accept(g_playerState.mission, g_missionOffers[idx])) {
                std::ostringstream ss;
                ss << "Accepted: " << g_playerState.mission.title << " (+$"
                   << g_playerState.mission.reward << ")";
                g_missionNotice = ss.str();
                LOGI("mission: accepted id=%d title=\"%s\" reward=%lld count=%d",
                     g_playerState.mission.id, g_playerState.mission.title.c_str(),
                     g_playerState.mission.reward, g_playerState.mission.targetCount);
                missionDirty = true;
                ++g_missionVersion;
            }
        } else if (docked && isMissionBoardBase(base) && action == 1 &&
                   g_playerState.mission.active) {
            std::string missionFaction = g_playerState.mission.faction;
            fldata::mission::abandon(g_playerState.mission);
            if (!missionFaction.empty())
                applyRepEventLocked(missionFaction, "random_mission_abortion");
            ++g_playerState.mission.serial;
            g_missionNotice = "Mission abandoned";
            LOGI("mission: abandoned");
            missionDirty = true;
            ++g_missionVersion;
        } else {
            g_missionNotice = "Job board is only available while docked at " +
                              resolveNickname("Li01_08_base");
            ++g_missionVersion;
        }
    }
    // Job board offers are generated only at Manhattan and refresh after accept/abandon/complete.
    static bool boardOpen = false;
    static std::string boardBase;
    static int boardSerial = -1;
    bool onBoard = docked && isMissionBoardBase(base);
    if (onBoard) {
        if (changed || !boardOpen || boardBase != base ||
            boardSerial != g_playerState.mission.serial) {
            if (changed && !missionDirty) g_missionNotice.clear();
            rebuildMissionOffersLocked(vfs, r, systemNick, base);
            boardOpen = true;
            boardBase = base;
            boardSerial = g_playerState.mission.serial;
        }
    } else if (boardOpen || !g_missionOffers.empty()) {
        g_missionOffers.clear();
        boardOpen = false;
        boardBase.clear();
        boardSerial = -1;
        ++g_missionVersion;
    }
    g_missionBoardOpen = onBoard;
    applyMissionTargetNamesLocked();
    if (vfs) processDealerActionLocked(*vfs, docked, base);
    if (changed || forceSave || missionDirty || campaignDirty) savePlayerStateLocked();
    if (docked != prevDocked) {
        AndroidAudio::play(docked ? "ui_use_shield_battery_success" : "ui_use_nanobots_success");
    }
    prevDocked = docked;
    prevStationIdx = docked ? dockSnap.dockedIndex : -1;
}

void renderThread(ANativeWindow* window) {
    Renderer r;
    std::string activeModelPath, activeMaterialPath;
    std::string activeSystemNick;
    std::unique_ptr<fldata::Vfs> sceneVfs;
    std::unique_ptr<AssetStore> sceneAssets;
    auto start = std::chrono::steady_clock::now();

    if (!createInstance(r)) goto cleanup;
    if (!createSurface(r, window)) goto cleanup;
    if (!pickPhysicalDevice(r)) goto cleanup;

    {
        uint32_t extCount = 0;
        VkResult res = vkEnumerateDeviceExtensionProperties(r.physicalDevice, nullptr, &extCount, nullptr);
        if (!vkOk(res, "vkEnumerateDeviceExtensionProperties(count)")) goto cleanup;
        std::vector<VkExtensionProperties> exts(extCount);
        if (extCount > 0) {
            res = vkEnumerateDeviceExtensionProperties(r.physicalDevice, nullptr, &extCount, exts.data());
            if (!vkOk(res, "vkEnumerateDeviceExtensionProperties(list)")) goto cleanup;
        }
        if (!extensionSupported(exts, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) {
            LOGE("Missing device extension %s", VK_KHR_SWAPCHAIN_EXTENSION_NAME);
            setGpuInfo(std::string("Error: missing ") + VK_KHR_SWAPCHAIN_EXTENSION_NAME);
            goto cleanup;
        }
        bool hasDriverProps = extensionSupported(exts, VK_KHR_DRIVER_PROPERTIES_EXTENSION_NAME);
        auto getProps2 = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties2>(
                vkGetInstanceProcAddr(r.instance, "vkGetPhysicalDeviceProperties2"));
        if (!getProps2) hasDriverProps = false;

        VkPhysicalDeviceDriverProperties driverProps{};
        driverProps.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES;
        VkPhysicalDeviceProperties2 props2{};
        props2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
        if (hasDriverProps) props2.pNext = &driverProps;
        if (getProps2) {
            getProps2(r.physicalDevice, &props2);
        } else {
            vkGetPhysicalDeviceProperties(r.physicalDevice, &props2.properties);
        }
        const VkPhysicalDeviceProperties& props = props2.properties;

        char buf[1024];
        uint32_t apiMajor = VK_API_VERSION_MAJOR(props.apiVersion);
        uint32_t apiMinor = VK_API_VERSION_MINOR(props.apiVersion);
        uint32_t apiPatch = VK_API_VERSION_PATCH(props.apiVersion);
        if (hasDriverProps) {
            std::snprintf(buf, sizeof(buf),
                          "GPU: %s | driver: %s (%s) | driverVersion: 0x%08x | Vulkan %u.%u.%u | vendor 0x%04x device 0x%04x",
                          props.deviceName, driverProps.driverName, driverProps.driverInfo,
                          props.driverVersion, apiMajor, apiMinor, apiPatch,
                          props.vendorID, props.deviceID);
        } else {
            std::snprintf(buf, sizeof(buf),
                          "GPU: %s | driverVersion: 0x%08x | Vulkan %u.%u.%u | vendor 0x%04x device 0x%04x",
                          props.deviceName, props.driverVersion,
                          apiMajor, apiMinor, apiPatch, props.vendorID, props.deviceID);
        }
        for (char* p = buf; *p; ++p) {
            if (*p == '\n' || *p == '\r') *p = ' ';
        }
        LOGI("%s", buf);
        setGpuInfo(buf);

        if (!createLogicalDevice(r, hasDriverProps)) goto cleanup;
    }

    if (!createSwapchain(r)) goto cleanup;
    if (!createCommandsAndSync(r)) goto cleanup;
    if (!createDescriptorResources(r)) goto cleanup;
    if (!createGraphicsPipeline(r)) goto cleanup;
    {
        std::string modelPath, materialPath, importRoot;
        {
            std::lock_guard<std::mutex> lock(g_pathMutex);
            modelPath = g_modelPath;
            materialPath = g_materialPath;
            importRoot = g_importRoot;
        }
        if (modelPath.empty() || materialPath.empty()) {
            setSceneInfo("Error: no ship paths configured");
        } else {
            // Absolute paths keep the TASK-0008 dev intent-extra override alive;
            // imported data is always resolved case-insensitively through VFS.
            bool absoluteOverride = !modelPath.empty() && modelPath[0] == '/';
            sceneVfs = std::make_unique<fldata::Vfs>(absoluteOverride ? "/" : importRoot);
            if (sceneVfs->empty()) {
                setSceneInfo("Error: no imported Freelancer data");
            } else {
                {
                    auto rd = [&](const char* path) {
                        std::string b, e;
                        return sceneVfs->readFile(path, b, &e) ? b : std::string();
                    };
                    g_factions = fldata::faction::parseIni(
                        rd("DATA/INITIALWORLD.ini"), rd("DATA/MISSIONS/empathy.ini"),
                        rd("DATA/MISSIONS/faction_prop.ini"), rd("DATA/MISSIONS/mbases.ini"),
                        rd("DATA/CHARACTERS/newcharacter.ini"));
                    LOGI("factions: loaded=%zu bases=%zu player=%s", g_factions.factions.size(),
                         g_factions.baseFaction.size(), g_factions.playerFaction.c_str());
                }
                initResourceNames(*sceneVfs);
                buildUniverseMapSnapshot(*sceneVfs);
                activeModelPath = modelPath;
                activeMaterialPath = materialPath;
                sceneAssets = std::make_unique<AssetStore>(r, *sceneVfs);
                float spawnPos[3] = {0, 300, 2400};
                float spawnYaw = 0.0f;
                bool nearGate = g_devNearGate.load();
                bool savedState = false;
                std::string startSystem = "Li01";
                float audioVolume = 0.8f;
                bool audioMuted = false;
                {
                    std::lock_guard<std::mutex> lock(g_tradeMutex);
                    savedState = loadTradeStateFromDiskLocked(*sceneVfs);
                    if (savedState && !g_playerState.system.empty()) {
                        startSystem = g_playerState.system;
                    }
                    audioVolume = g_playerState.audioVolume;
                    audioMuted = g_playerState.audioMuted;
                    applyLoadoutStateLocked(*sceneVfs, &activeModelPath, &activeMaterialPath);
                }
                bool loaded = loadScene(r, *sceneVfs, *sceneAssets, activeModelPath,
                                        activeMaterialPath, startSystem,
                                        startSystem == "Li01" ? "Li01_08" : "", nearGate,
                                        nearGate, g_devNearLane.load(), spawnPos, spawnYaw);
                if (!loaded && startSystem != "Li01") {
                    std::lock_guard<std::mutex> lock(g_tradeMutex);
                    resetNewGameLocked(*sceneVfs, "Save system failed to load - started new game");
                    applyLoadoutStateLocked(*sceneVfs, &activeModelPath, &activeMaterialPath);
                    savedState = false;
                    startSystem = "Li01";
                    loaded = loadScene(r, *sceneVfs, *sceneAssets, activeModelPath,
                                       activeMaterialPath, "Li01", "Li01_08", nearGate, nearGate,
                                       g_devNearLane.load(), spawnPos, spawnYaw);
                }
                if (loaded) {
                    activeSystemNick = startSystem;
                    {
                        std::lock_guard<std::mutex> lock(g_flightMutex);
                        for (int a = 0; a < 3; ++a) {
                            g_flight.pos[a] = spawnPos[a];
                            g_homeSpawnPos[a] = spawnPos[a];
                        }
                        g_flight.yaw = spawnYaw;
                        g_homeSpawnYaw = spawnYaw;
                        g_flight.pitch = 0.0f;
                        g_flight.roll = 0.0f;
                        g_flight.speed = 0.0f;
                        g_dock = fldata::docking::State{};
                        g_targetIndex = -1;
                    }
                    if (savedState) {
                        {
                            std::lock_guard<std::mutex> lock(g_tradeMutex);
                            applyLoadoutStateLocked(*sceneVfs, nullptr, nullptr);
                        }
                        applySavedPlayerState(r);
                    }
                    AndroidAudio::init(sceneVfs.get(), audioVolume, audioMuted);
                } else {
                    AndroidAudio::init(sceneVfs.get(), audioVolume, audioMuted);
                }
                applySettingsLive(settingsCopy());
            }
        }
    }

    {
        uint64_t frame = 0;
        auto lastStep = std::chrono::steady_clock::now();
        auto lastAutoSave = std::chrono::steady_clock::now();
        auto lastAudioLog = lastAutoSave;
        bool deathActive = false;
        bool deathRespawnPending = false;
        float deathRemaining = 0.0f;
        std::string deathHomeSystem;
        std::string deathHomeStation;
        float accumulator = 0.0f;
        while (g_running.load()) {
            auto now = std::chrono::steady_clock::now();
            float dt = std::chrono::duration<float>(now - lastStep).count();
            lastStep = now;
            dt = std::min(dt, 0.25f);
            const auto settings = settingsCopy();
            if (g_paused.load()) {
                accumulator = 0.0f;
            } else {
                accumulator += dt;
            }
            const float invert = settings.invertY ? -1.0f : 1.0f;
            fldata::flight::Input in{g_inputSteerX.load() * settings.touchSensitivity,
                                     g_inputSteerY.load() * settings.touchSensitivity * invert,
                                     g_inputThrottle.load()};
            bool needJumpReload = false;
            {
                std::lock_guard<std::mutex> lock(g_flightMutex);
                auto dist2To = [&](int i) {
                    const auto& o = r.systemObjects[i];
                    float dx = o.pos[0] - g_flight.pos[0];
                    float dy = o.pos[1] - g_flight.pos[1];
                    float dz = o.pos[2] - g_flight.pos[2];
                    return dx * dx + dy * dy + dz * dz;
                };
                if (jumpActive()) g_cmdTarget.exchange(false);
                if (g_tradelane.phase != fldata::tradelane::Phase::Idle) g_cmdTarget.exchange(false);
                if (g_cmdTarget.exchange(false)) {
                    std::vector<int> cand;
                    for (int i = 0; i < static_cast<int>(r.systemObjects.size()); ++i) {
                        const auto& o = r.systemObjects[i];
                        if (o.dockable || o.isJumpGate || o.isJumpHole || o.isTradelaneRing)
                            cand.push_back(i);
                    }
                    std::sort(cand.begin(), cand.end(), [&](int a, int b) {
                        float da = dist2To(a), db = dist2To(b);
                        return da != db ? da < db : a < b;
                    });
                    if (cand.empty()) {
                        g_targetIndex = -1;
                    } else {
                        auto it = std::find(cand.begin(), cand.end(), g_targetIndex);
                        g_targetIndex = it == cand.end()
                                            ? cand[0]
                                            : cand[(static_cast<size_t>(it - cand.begin()) + 1) % cand.size()];
                    }
                }
                int mapTarget = g_mapTargetRequest.exchange(-1);
                if (mapTarget >= 0 && mapTarget < static_cast<int>(r.systemObjects.size())) {
                    g_targetIndex = mapTarget;
                }
                bool laneActive = g_tradelane.phase != fldata::tradelane::Phase::Idle;
                if (g_cmdTradelane.exchange(false)) {
                    if (laneActive) {
                        fldata::tradelane::cancel(g_tradelane);
                        LOGI("Tradelane exit: early exit at (%.0f, %.0f, %.0f)",
                             g_flight.pos[0], g_flight.pos[1], g_flight.pos[2]);
                        laneActive = false;
                    } else if (!jumpActive() && g_dock.phase == fldata::docking::Phase::Free) {
                        int ti = g_targetIndex;
                        if (ti >= 0 && ti < static_cast<int>(r.systemObjects.size()) &&
                            r.systemObjects[ti].isTradelaneRing) {
                            float fwd[3];
                            fldata::flight::forward(g_flight, fwd);
                            if (fldata::tradelane::requestEnter(
                                    g_tradelane, g_ringGraph, ti, g_flight.pos, fwd,
                                    g_flight.yaw, g_flight.pitch)) {
                                const auto& farNode = g_ringGraph.rings[g_tradelane.path.back()];
                                if (farNode.objectIndex >= 0) g_targetIndex = farNode.objectIndex;
                                LOGI("Tradelane enter: lane=%d dest=%d rings=%zu speed=%.0f",
                                     g_tradelane.laneId, g_tradelane.destinationTextId,
                                     g_tradelane.path.size(), g_tradelane.speed);
                                if (g_tradelane.path.size() >= 2) {
                                    const auto& a = g_ringGraph.rings[g_tradelane.path[0]];
                                    const auto& b = g_ringGraph.rings[g_tradelane.path[1]];
                                    if (g_campaignInterpreter.dispatch(
                                            "TLEntered", "Player", a.nickname, b.nickname)) {
                                        savePlayerStateLocked();
                                    }
                                }
                                laneActive = true;
                            } else {
                                LOGI("Tradelane rejected: target=%s dist=%.0f m",
                                     r.systemObjects[ti].nickname.c_str(),
                                     std::sqrt(
                                         (g_flight.pos[0] - r.systemObjects[ti].pos[0]) *
                                             (g_flight.pos[0] - r.systemObjects[ti].pos[0]) +
                                         (g_flight.pos[1] - r.systemObjects[ti].pos[1]) *
                                             (g_flight.pos[1] - r.systemObjects[ti].pos[1]) +
                                         (g_flight.pos[2] - r.systemObjects[ti].pos[2]) *
                                             (g_flight.pos[2] - r.systemObjects[ti].pos[2])));
                            }
                        } else {
                            LOGI("Tradelane rejected: target is not a tradelane ring");
                        }
                    }
                }
                if (laneActive) {
                    g_cmdJump.exchange(false);
                    g_cmdDock.exchange(false);
                    g_cmdLaunch.exchange(false);
                }
                if (g_cmdJump.exchange(false)) {
                    int ti = g_targetIndex;
                    if (!jumpActive() && g_dock.phase == fldata::docking::Phase::Free && ti >= 0 &&
                        ti < static_cast<int>(r.systemObjects.size())) {
                        const auto& o = r.systemObjects[ti];
                        float dx = o.pos[0] - g_flight.pos[0];
                        float dy = o.pos[1] - g_flight.pos[1];
                        float dz = o.pos[2] - g_flight.pos[2];
                        float surface = fldata::jump::surfaceDistance(
                            std::sqrt(dx * dx + dy * dy + dz * dz), o.radius);
                        fldata::SystemObject jo;
                        jo.nickname = o.nickname;
                        jo.isJumpGate = o.isJumpGate;
                        jo.isJumpHole = o.isJumpHole;
                        jo.gotoSystem = o.gotoSystem;
                        jo.gotoObject = o.gotoObject;
                        jo.gotoEffect = o.gotoEffect;
                        bool inRange = surface <= fldata::jump::kJumpRange;
                        if (fldata::jump::requestJump(g_jump, ti, jo, inRange)) {
                            for (int a = 0; a < 3; ++a) g_jumpStartPos[a] = g_flight.pos[a];
                            g_jumpOriginYaw = g_flight.yaw;
                            g_jumpOriginPitch = g_flight.pitch;
                            g_flight.speed = 0.0f;
                            LOGI("Jump start: target %s -> %s (exit %s) surface=%.0f m",
                                 o.nickname.c_str(), g_jump.destSystem.c_str(),
                                 g_jump.exitObject.c_str(), surface);
                        } else {
                            LOGI("Jump rejected: target=%s surface=%.0f m inRange=%d",
                                 o.nickname.c_str(), surface, inRange ? 1 : 0);
                        }
                    }
                }
                if (jumpActive()) {
                    // Controls are locked during the jump sequence.
                    g_cmdDock.exchange(false);
                    g_cmdLaunch.exchange(false);
                }
                if (g_cmdDock.exchange(false)) {
                    int ti = g_targetIndex;
                    if (g_dock.phase == fldata::docking::Phase::Free && ti >= 0 &&
                        ti < static_cast<int>(r.systemObjects.size()) && r.systemObjects[ti].dockable) {
                        const auto& o = r.systemObjects[ti];
                        float dx = g_flight.pos[0] - o.pos[0];
                        float dy = g_flight.pos[1] - o.pos[1];
                        float dz = g_flight.pos[2] - o.pos[2];
                        float surface = std::max(0.0f, std::sqrt(dx * dx + dy * dy + dz * dz) - o.radius);
                        std::string baseNick = o.base.empty() ? o.nickname : o.base;
                        std::string stationFaction = g_factions.baseFactionFor(baseNick);
                        bool denied = false;
                        if (!stationFaction.empty()) {
                            float rep = 0.0f;
                            {
                                std::lock_guard<std::mutex> lock(g_tradeMutex);
                                rep = repForLocked(stationFaction);
                            }
                            denied = g_factions.attitude(rep) == fldata::faction::Attitude::Hostile;
                            if (denied) {
                                std::string msg = "Docking denied: hostile with " +
                                                  resolveNickname(stationFaction);
                                {
                                    std::lock_guard<std::mutex> lock(g_tradeMutex);
                                    g_missionNotice = msg;
                                }
                                LOGI("%s (base=%s rep=%.2f)", msg.c_str(), baseNick.c_str(), rep);
                            }
                        }
                        if (!denied &&
                            fldata::docking::requestDock(g_dock, ti, true,
                                                         surface <= kDockSurfaceRange)) {
                            g_flight.speed = 0.0f;
                        }
                    }
                }
                if (g_cmdLaunch.exchange(false)) {
                    fldata::docking::requestLaunch(g_dock);
                }
                int steps = 0;
                while (accumulator >= fldata::flight::kFixedDt && steps < 30) {
                    if (deathActive) {
                        deathRemaining -= fldata::flight::kFixedDt;
                        if (deathRemaining <= 0.0f) deathRespawnPending = true;
                        accumulator -= fldata::flight::kFixedDt;
                        ++steps;
                        continue;
                    }
                    if (jumpActive()) {
                        bool arrived = fldata::jump::step(g_jump, fldata::flight::kFixedDt);
                        float t = std::min(1.0f, g_jump.elapsed / fldata::jump::kJumpDuration);
                        float e = t * t * (3.0f - 2.0f * t);
                        const auto& o = r.systemObjects[g_jump.gateIndex];
                        for (int a = 0; a < 3; ++a) {
                            g_flight.pos[a] = g_jumpStartPos[a] + (o.pos[a] - g_jumpStartPos[a]) * e;
                        }
                        float dx = o.pos[0] - g_flight.pos[0];
                        float dy = o.pos[1] - g_flight.pos[1];
                        float dz = o.pos[2] - g_flight.pos[2];
                        float horiz = std::sqrt(dx * dx + dz * dz);
                        if (horiz > 1.0f) g_flight.yaw = std::atan2(dx, -dz);
                        if (std::sqrt(dx * dx + dy * dy + dz * dz) > 1.0f) {
                            g_flight.pitch = std::atan2(dy, horiz);
                        }
                        g_jumpFade = fldata::jump::fade(g_jump);
                        if (arrived) {
                            needJumpReload = true;
                            accumulator = 0.0f;
                            ++steps;
                            break;
                        }
                    } else if (g_tradelane.phase != fldata::tradelane::Phase::Idle) {
                        fldata::tradelane::Phase prevPhase = g_tradelane.phase;
                        int prevSeg = g_tradelane.segment;
                        std::string farNick;
                        if (!g_tradelane.path.empty()) {
                            farNick = g_ringGraph.rings[g_tradelane.path.back()].nickname;
                        }
                        bool done = fldata::tradelane::step(
                            g_tradelane, g_ringGraph, fldata::flight::kFixedDt);
                        for (int a = 0; a < 3; ++a) g_flight.pos[a] = g_tradelane.pos[a];
                        g_flight.yaw = g_tradelane.yaw;
                        g_flight.pitch = g_tradelane.pitch;
                        g_flight.roll = 0.0f;
                        if (done) {
                            if (g_campaignInterpreter.dispatch("TLExited", "Player", farNick)) {
                                savePlayerStateLocked();
                            }
                            LOGI("Tradelane complete: lane=%d dest=%d at (%.0f, %.0f, %.0f)",
                                 g_tradelane.laneId, g_tradelane.destinationTextId,
                                 g_flight.pos[0], g_flight.pos[1], g_flight.pos[2]);
                        } else if (g_tradelane.phase == fldata::tradelane::Phase::Transit &&
                                   (prevPhase == fldata::tradelane::Phase::Align ||
                                    g_tradelane.segment != prevSeg) &&
                                   g_tradelane.segment >= 1 &&
                                   g_tradelane.segment < static_cast<int>(g_tradelane.path.size())) {
                            const auto& a = g_ringGraph.rings[g_tradelane.path[g_tradelane.segment - 1]];
                            const auto& b = g_ringGraph.rings[g_tradelane.path[g_tradelane.segment]];
                            if (g_campaignInterpreter.dispatch(
                                    "TLEntered", "Player", a.nickname, b.nickname)) {
                                savePlayerStateLocked();
                            }
                        }
                    } else if (g_dock.phase == fldata::docking::Phase::Free) {
                        fldata::flight::step(g_flight, in, fldata::flight::kFixedDt);
                        if (settings.aimAssist > 0.0f && g_targetIndex >= 0 &&
                            g_targetIndex < static_cast<int>(r.systemObjects.size())) {
                            const auto& tgt = r.systemObjects[g_targetIndex];
                            float dx = tgt.pos[0] - g_flight.pos[0];
                            float dy = tgt.pos[1] - g_flight.pos[1];
                            float dz = tgt.pos[2] - g_flight.pos[2];
                            float horiz = std::sqrt(dx * dx + dz * dz);
                            if (horiz > 1.0f) {
                                float wantYaw = std::atan2(dx, -dz);
                                float wantPitch = std::atan2(dy, horiz);
                                float dYaw = std::remainder(wantYaw - g_flight.yaw, 6.2831853f);
                                float dPitch = wantPitch - g_flight.pitch;
                                float k = std::min(1.0f, settings.aimAssist * 2.5f *
                                                             fldata::flight::kFixedDt);
                                g_flight.yaw += dYaw * k;
                                g_flight.pitch = std::max(-fldata::flight::kMaxPitch,
                                    std::min(fldata::flight::kMaxPitch, g_flight.pitch + dPitch * k));
                            }
                        }
                    } else if (g_dock.phase == fldata::docking::Phase::Docking ||
                               g_dock.phase == fldata::docking::Phase::Launching) {
                        auto phase = g_dock.phase;
                        int stationIdx = g_dock.dockedIndex;
                        fldata::docking::step(g_dock, fldata::flight::kFixedDt);
                        if (phase == fldata::docking::Phase::Launching &&
                            g_dock.phase == fldata::docking::Phase::Free && stationIdx >= 0 &&
                            stationIdx < static_cast<int>(r.systemObjects.size())) {
                            const auto& o = r.systemObjects[stationIdx];
                            float dx = g_flight.pos[0] - o.pos[0];
                            float dy = g_flight.pos[1] - o.pos[1];
                            float dz = g_flight.pos[2] - o.pos[2];
                            float len = std::sqrt(dx * dx + dy * dy + dz * dz);
                            if (len < 1e-3f) { dx = 0.0f; dy = 0.0f; dz = 1.0f; len = 1.0f; }
                            float out = o.radius + 900.0f;
                            g_flight.pos[0] = o.pos[0] + dx / len * out;
                            g_flight.pos[1] = o.pos[1] + dy / len * out;
                            g_flight.pos[2] = o.pos[2] + dz / len * out;
                            g_flight.pitch = 0.0f;
                            g_flight.roll = 0.0f;
                            g_flight.speed = 0.0f;
                        }
                    }
                    if (r.npcLoaded && !jumpActive() &&
                        g_tradelane.phase == fldata::tradelane::Phase::Idle &&
                        g_dock.phase == fldata::docking::Phase::Free) {
                        float fwd[3];
                        fldata::flight::forward(g_flight, fwd);
                        {
                            std::lock_guard<std::mutex> lock(g_tradeMutex);
                            for (auto& npc : g_npcWorld.npcs) {
                                if (npc.active && !npc.faction.empty()) {
                                    npc.hostile =
                                        g_factions.attitude(repForLocked(npc.faction)) ==
                                        fldata::faction::Attitude::Hostile;
                                }
                            }
                        }
                        g_spawner.step(g_npcWorld, g_npcCatalog,
                                       {g_flight.pos[0], g_flight.pos[1], g_flight.pos[2]});
                        static int loggedSpawned = 0, loggedDespawned = 0;
                        if (g_spawner.spawnedTotal != loggedSpawned ||
                            g_spawner.despawnedTotal != loggedDespawned) {
                            LOGI("population: spawn active=%d spawned=%d despawned=%d last=%s/%s/%s/%s",
                                 g_spawner.activePopulation(g_npcWorld), g_spawner.spawnedTotal,
                                 g_spawner.despawnedTotal, g_spawner.lastZone.c_str(),
                                 g_spawner.lastEncounter.c_str(), g_spawner.lastFaction.c_str(),
                                 g_spawner.lastShip.c_str());
                            loggedSpawned = g_spawner.spawnedTotal;
                            loggedDespawned = g_spawner.despawnedTotal;
                        }
                        fldata::npc::step(g_npcWorld, g_npcCatalog, fldata::flight::kFixedDt,
                                          {g_flight.pos[0], g_flight.pos[1], g_flight.pos[2]},
                                          {fwd[0], fwd[1], fwd[2]}, g_fireHeld.load());
                        const fldata::audio::Vec3 listenerPos{g_flight.pos[0], g_flight.pos[1],
                                                              g_flight.pos[2]};
                        const fldata::audio::Vec3 listenerRight{-fwd[2], 0.0f, fwd[0]};
                        AndroidAudio::setListener(listenerPos, listenerRight);
                        for (const std::string& ev : g_npcWorld.events) {
                            LOGI("npc: %s", ev.c_str());
                            if (ev == "player fire") {
                                AndroidAudio::play("fire_laser1");
                            } else if (ev.rfind("npc fire ", 0) == 0) {
                                std::string who = ev.substr(9);
                                for (const auto& npc : g_npcWorld.npcs) {
                                    if (npc.active && npc.alive && npc.name == who) {
                                        fldata::audio::Vec3 p{npc.pos.x, npc.pos.y, npc.pos.z};
                                        AndroidAudio::play("fire_laser2", &p);
                                        break;
                                    }
                                }
                            }
                            if (ev.rfind("kill ", 0) == 0) {
                                std::string victim = ev.substr(5);
                                std::string killedFaction;
                                for (const auto& npc : g_npcWorld.npcs) {
                                    if (npc.name == victim && !npc.faction.empty()) {
                                        killedFaction = npc.faction;
                                        break;
                                    }
                                }
                                std::lock_guard<std::mutex> lock(g_tradeMutex);
                                if (g_recentKills.size() < 32) g_recentKills.push_back(victim);
                                if (!killedFaction.empty()) {
                                    applyRepEventLocked(killedFaction, "object_destruction");
                                    savePlayerStateLocked();
                                }
                            }
                        }
                        if (g_npcWorld.playerDead && !deathActive) {
                            deathActive = true;
                            deathRemaining = 3.0f;
                            fldata::trade::DeathPenalty penalty;
                            bool missionFailed = false;
                            int deaths = 0;
                            {
                                std::lock_guard<std::mutex> lock(g_tradeMutex);
                                deathHomeSystem = g_playerState.homeSystem;
                                deathHomeStation = g_playerState.homeStation;
                                penalty = fldata::trade::applyDeathPenalty(g_playerState);
                                deaths = g_playerState.deaths;
                                if (g_playerState.mission.active) {
                                    missionFailed = true;
                                    if (!g_playerState.mission.faction.empty()) {
                                        applyRepEventLocked(g_playerState.mission.faction,
                                                            "random_mission_failure");
                                    }
                                    g_playerState.mission.active = false;
                                    ++g_missionVersion;
                                    g_missionNotice = "Mission failed: ship destroyed";
                                }
                                savePlayerStateLocked();
                            }
                            char dbuf[512];
                            std::snprintf(dbuf, sizeof(dbuf),
                                          "SHIP DESTROYED\nKilled by %s (%s)\nCredits lost: %lld\nCargo lost: %d units\n%s\nRespawning at %s...",
                                          g_npcWorld.playerDeathKiller.empty()
                                              ? "Unknown"
                                              : g_npcWorld.playerDeathKiller.c_str(),
                                          g_npcWorld.playerDeathFaction.empty()
                                              ? "Unknown"
                                              : g_npcWorld.playerDeathFaction.c_str(),
                                          penalty.creditsLost, penalty.cargoUnitsLost,
                                          missionFailed ? "Mission failed" : "No active mission",
                                          deathHomeStation.empty()
                                              ? "last base (system spawn)"
                                              : resolveNickname(deathHomeStation).c_str());
                            {
                                std::lock_guard<std::mutex> lock(g_infoMutex);
                                g_deathInfo = dbuf;
                            }
                            LOGI("death: killer=%s faction=%s deaths=%d creditsLost=%lld cargoLost=%d missionFailed=%d home=%s/%s",
                                 g_npcWorld.playerDeathKiller.c_str(),
                                 g_npcWorld.playerDeathFaction.c_str(), deaths,
                                 penalty.creditsLost, penalty.cargoUnitsLost,
                                 missionFailed ? 1 : 0, deathHomeSystem.c_str(),
                                 deathHomeStation.c_str());
                        }
                    }
                    accumulator -= fldata::flight::kFixedDt;
                    ++steps;
                }
                if (accumulator > fldata::flight::kFixedDt * 4) accumulator = 0.0f;
            }
            if (deathRespawnPending) {
                deathRespawnPending = false;
                bool ok = true;
                if (deathHomeSystem.empty() || deathHomeSystem != activeSystemNick) {
                    float dummyPos[3] = {0, 300, 2400};
                    float dummyYaw = 0.0f;
                    ok = !deathHomeSystem.empty() && sceneVfs && sceneAssets &&
                         !activeModelPath.empty() &&
                         loadScene(r, *sceneVfs, *sceneAssets, activeModelPath, activeMaterialPath,
                                   deathHomeSystem, "", false, false, false, dummyPos, dummyYaw);
                    if (ok) activeSystemNick = deathHomeSystem;
                }
                if (ok) {
                    float homePos[3] = {g_homeSpawnPos[0], g_homeSpawnPos[1], g_homeSpawnPos[2]};
                    float homeYaw = g_homeSpawnYaw;
                    findHomeSpawn(r, deathHomeStation, homePos, homeYaw);
                    {
                        std::lock_guard<std::mutex> lock(g_flightMutex);
                        for (int a = 0; a < 3; ++a) g_flight.pos[a] = homePos[a];
                        g_flight.yaw = homeYaw;
                        g_flight.pitch = 0.0f;
                        g_flight.roll = 0.0f;
                        g_flight.speed = 0.0f;
                        g_dock = fldata::docking::State{};
                        g_targetIndex = -1;
                    }
                    {
                        std::lock_guard<std::mutex> lock(g_tradeMutex);
                        fldata::npc::revivePlayer(g_npcWorld);
                        g_playerState.system = activeSystemNick;
                        savePlayerStateLocked();
                    }
                    {
                        std::lock_guard<std::mutex> lock(g_infoMutex);
                        g_deathInfo.clear();
                    }
                    LOGI("death: respawned at base %s in %s pos=(%.0f,%.0f,%.0f)",
                         deathHomeStation.c_str(), activeSystemNick.c_str(), homePos[0],
                         homePos[1], homePos[2]);
                }
                deathActive = false;
            }
            if (needJumpReload) {
                std::string dest = g_jump.destSystem;
                std::string exitObj = g_jump.exitObject;
                std::string origin = activeSystemNick;
                float spawnPos[3] = {0, 300, 2400};
                float spawnYaw = 0.0f;
                bool ok = false;
                if (sceneVfs && sceneAssets && !activeModelPath.empty()) {
                    ok = loadScene(r, *sceneVfs, *sceneAssets, activeModelPath, activeMaterialPath,
                                   dest, exitObj, true, false, false, spawnPos, spawnYaw);
                }
                if (ok) {
                    activeSystemNick = dest;
                    {
                        std::lock_guard<std::mutex> lock(g_flightMutex);
                        for (int a = 0; a < 3; ++a) g_flight.pos[a] = spawnPos[a];
                        g_flight.yaw = spawnYaw;
                        g_flight.pitch = 0.0f;
                        g_flight.roll = 0.0f;
                        g_flight.speed = 0.0f;
                        g_dock = fldata::docking::State{};
                        g_targetIndex = -1;
                    }
                    fldata::jump::reset(g_jump);
                    g_jumpArrivalFade = 1.0f;
                    g_jumpFade = 1.0f;
                    ++g_jumpCount;
                    LOGI("Jump #%d complete: now in %s near exit %s at (%.0f, %.0f, %.0f) yaw=%.2f",
                         g_jumpCount, dest.c_str(), exitObj.c_str(),
                         spawnPos[0], spawnPos[1], spawnPos[2], spawnYaw);
                } else {
                    LOGI("Jump to %s failed, returning to %s", dest.c_str(), origin.c_str());
                    bool restored = false;
                    if (sceneVfs && sceneAssets && !activeModelPath.empty()) {
                        restored = loadScene(r, *sceneVfs, *sceneAssets, activeModelPath,
                                             activeMaterialPath, origin, "", false, false, false,
                                             spawnPos, spawnYaw);
                    }
                    fldata::jump::reset(g_jump);
                    g_jumpArrivalFade = 0.0f;
                    g_jumpFade = 0.0f;
                    if (restored) {
                        {
                            std::lock_guard<std::mutex> lock(g_flightMutex);
                            for (int a = 0; a < 3; ++a) g_flight.pos[a] = g_jumpStartPos[a];
                            g_flight.yaw = g_jumpOriginYaw;
                            g_flight.pitch = g_jumpOriginPitch;
                            g_flight.roll = 0.0f;
                            g_flight.speed = 0.0f;
                            g_dock = fldata::docking::State{};
                            g_targetIndex = -1;
                        }
                        setSceneInfo("Error: jump to " + dest + " failed; returned to " + origin +
                                     " | " + dest + " load error shown below");
                    } else {
                        setSceneInfo("Error: jump to " + dest + " failed and " + origin +
                                     " could not be restored");
                    }
                }
            } else if (!jumpActive() && g_jumpArrivalFade > 0.0f) {
                g_jumpArrivalFade = std::max(0.0f, g_jumpArrivalFade - dt * 1.8f);
                g_jumpFade = g_jumpArrivalFade;
            } else if (!jumpActive()) {
                g_jumpFade = 0.0f;
            }
            bool periodicSave = false;
            {
                auto saveNow = std::chrono::steady_clock::now();
                if (std::chrono::duration<float>(saveNow - lastAudioLog).count() >= 10.0f) {
                    lastAudioLog = saveNow;
                    AndroidAudio::logStatus();
                }
                if (std::chrono::duration<float>(saveNow - lastAutoSave).count() >= 5.0f) {
                    lastAutoSave = saveNow;
                    periodicSave = true;
                }
            }
            syncTradeState(r, activeSystemNick, sceneVfs.get(), periodicSave);
            if (g_campaignTeleportReady.exchange(false)) {
                std::lock_guard<std::mutex> lock(g_flightMutex);
                g_flight.pos[0] = g_campaignTeleportX.load();
                g_flight.pos[1] = g_campaignTeleportY.load();
                g_flight.pos[2] = g_campaignTeleportZ.load();
            }
            if (g_mapOpen.load() && !activeSystemNick.empty()) {
                std::string snapshot = buildSystemMapSnapshot(r, activeSystemNick);
                std::lock_guard<std::mutex> lock(g_mapMutex);
                g_mapCurrentNick = activeSystemNick;
                g_mapSystemSnapshot = std::move(snapshot);
            }
            if (g_newGameRequested.exchange(false) && sceneVfs && sceneAssets) {
                std::string newModel = activeModelPath;
                std::string newMat = activeMaterialPath;
                std::string home = "Li01";
                std::string startBase = "Li01_01_Base";
                {
                    std::lock_guard<std::mutex> lock(g_tradeMutex);
                    ensureCampaignDataLocked(*sceneVfs);
                    if (!g_newCharacter.base.empty())
                        startBase = g_newCharacter.base;
                    g_playerState = fldata::trade::PlayerState{};
                    g_playerState.credits =
                        g_newCharacter.money > 0 ? g_newCharacter.money : 2000;
                    g_playerState.system = home;
                    g_playerState.shipNick =
                        g_newCharacter.ship.empty() ? "ge_fighter"
                                                    : g_newCharacter.ship;
                    g_playerState.docked = true;
                    g_playerState.station = startBase;
                    g_playerState.homeSystem = home;
                    g_playerState.homeStation = startBase;
                    g_playerState.reputation = g_factions.startingReputation();
                    g_campaignInterpreter.startNewGame(startBase);
                    g_campaignInterpreter.dispatch("BaseEnter", startBase);
                    g_campaignDockBase = startBase;
                    campaignSyncToPlayerLocked();
                    g_campaignInitialized = true;
                    applyLoadoutStateLocked(*sceneVfs, &newModel, &newMat);
                    savePlayerStateLocked();
                }
                float spawnPos[3] = {0, 300, 2400};
                float spawnYaw = 0.0f;
                if (loadScene(r, *sceneVfs, *sceneAssets, newModel, newMat, home, startBase,
                              false, false, false, spawnPos, spawnYaw)) {
                    activeModelPath = newModel;
                    activeMaterialPath = newMat;
                    applySavedPlayerState(r);
                    {
                        std::lock_guard<std::mutex> lock(g_flightMutex);
                        g_targetIndex = g_dock.targetIndex;
                        g_tradelane = fldata::tradelane::TransitState{};
                    }
                    LOGI("new game: reset to Li01 docked at %s", startBase.c_str());
                } else {
                    LOGE("new game: failed to load Li01");
                }
            }
            if (g_shipReloadRequested && sceneVfs && sceneAssets) {
                g_shipReloadRequested = false;
                std::string newModel = g_shipReloadModelPath;
                std::string newMat = g_shipReloadMaterialPath;
                float spawnPos[3] = {0, 300, 2400};
                float spawnYaw = 0.0f;
                if (loadScene(r, *sceneVfs, *sceneAssets, newModel, newMat, activeSystemNick,
                              "", false, false, false, spawnPos, spawnYaw)) {
                    activeModelPath = newModel;
                    activeMaterialPath = newMat;
                    applySavedPlayerState(r);
                    LOGI("dealer: ship model reloaded %s", newModel.c_str());
                } else {
                    LOGE("dealer: ship model reload failed %s", newModel.c_str());
                }
            }
            if (g_graphicsDirty.exchange(false)) {
                LOGI("Graphics settings changed, recreating scene targets");
                if (!recreateSceneTargets(r)) break;
            }
            if (g_resizeRequested.exchange(false)) {
                LOGI("Surface resized to %ux%u, recreating swapchain",
                     g_windowWidth.load(), g_windowHeight.load());
                if (!recreateSwapchain(r)) break;
            }
            if (!renderFrame(r, frame, start)) break;
        }
    }

cleanup:
    AndroidAudio::shutdown();
    destroyRenderer(r);
    LOGI("Render thread stopped after %llu presented frames",
         static_cast<unsigned long long>(g_frameCount.load()));
    ANativeWindow_release(window);
    g_running.store(false);
}

void stopThread() {
    if (g_thread.joinable()) LOGI("Stopping render thread");
    g_running.store(false);
    if (g_thread.joinable()) {
        g_thread.join();
    }
}

}  // namespace

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeSurfaceCreated(
    JNIEnv* env, jclass, jobject surface, jint width, jint height) {
    stopThread();
    ANativeWindow* window = ANativeWindow_fromSurface(env, surface);
    if (!window) {
        LOGE("ANativeWindow_fromSurface returned null");
        setGpuInfo("Error: ANativeWindow_fromSurface returned null");
        return;
    }
    g_windowWidth.store(static_cast<uint32_t>(width > 0 ? width : 0));
    g_windowHeight.store(static_cast<uint32_t>(height > 0 ? height : 0));
    g_resizeRequested.store(false);
    g_running.store(true);
    LOGI("Surface created %dx%d, starting render thread", width, height);
    g_thread = std::thread(renderThread, window);
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeSurfaceChanged(
    JNIEnv*, jclass, jint width, jint height) {
    if (width > 0) g_windowWidth.store(static_cast<uint32_t>(width));
    if (height > 0) g_windowHeight.store(static_cast<uint32_t>(height));
    g_resizeRequested.store(true);
    LOGI("Surface changed %dx%d", width, height);
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeSurfaceDestroyed(JNIEnv*, jclass) {
    LOGI("Surface destroyed");
    stopThread();
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetGpuInfo(JNIEnv* env, jclass) {
    std::string info;
    {
        std::lock_guard<std::mutex> lock(g_infoMutex);
        info = g_gpuInfo;
    }
    return env->NewStringUTF(info.c_str());
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeSetAudioPaused(JNIEnv*, jclass, jboolean paused) {
    bool p = paused != 0;
    g_paused.store(p);
    AndroidAudio::setPaused(p);
    if (p) {
        g_inputSteerX.store(0.0f);
        g_inputSteerY.store(0.0f);
        g_inputThrottle.store(0.0f);
    }
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_freelancer_android_MainActivity_nativeGetAudioMuted(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(g_tradeMutex);
    return g_playerState.audioMuted ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jfloat JNICALL
Java_com_freelancer_android_MainActivity_nativeGetAudioVolume(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(g_tradeMutex);
    return g_playerState.audioVolume;
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeSetAudioMuted(JNIEnv*, jclass, jboolean muted) {
    const bool m = muted != 0;
    {
        std::lock_guard<std::mutex> lock(g_tradeMutex);
        g_playerState.audioMuted = m;
        savePlayerStateLocked();
    }
    AndroidAudio::setMuted(m);
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeSetAudioVolume(JNIEnv*, jclass, jfloat volume) {
    float v = volume;
    if (!std::isfinite(v)) v = 0.8f;
    v = std::clamp(v, 0.0f, 1.0f);
    {
        std::lock_guard<std::mutex> lock(g_tradeMutex);
        g_playerState.audioVolume = v;
        savePlayerStateLocked();
    }
    AndroidAudio::setVolume(v);
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativePlayUiSound(JNIEnv*, jclass) {
    AndroidAudio::play("ui_click");
}

extern "C" JNIEXPORT jlong JNICALL
Java_com_freelancer_android_MainActivity_nativeGetFrameCount(JNIEnv*, jclass) {
    return static_cast<jlong>(g_frameCount.load());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetSceneInfo(JNIEnv* env, jclass) {
    std::string info;
    {
        std::lock_guard<std::mutex> lock(g_infoMutex);
        info = g_sceneInfo;
    }
    return env->NewStringUTF(info.c_str());
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeSetAssetPaths(
    JNIEnv* env, jclass, jstring modelPath, jstring materialPath) {
    const char* modelChars = modelPath ? env->GetStringUTFChars(modelPath, nullptr) : nullptr;
    const char* materialChars = materialPath ? env->GetStringUTFChars(materialPath, nullptr) : nullptr;
    {
        std::lock_guard<std::mutex> lock(g_pathMutex);
        g_modelPath = modelChars ? modelChars : "";
        g_materialPath = materialChars ? materialChars : "";
    }
    if (modelChars) env->ReleaseStringUTFChars(modelPath, modelChars);
    if (materialChars) env->ReleaseStringUTFChars(materialPath, materialChars);
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeSetImportRoot(
    JNIEnv* env, jclass, jstring importRoot) {
    const char* chars = importRoot ? env->GetStringUTFChars(importRoot, nullptr) : nullptr;
    {
        std::lock_guard<std::mutex> lock(g_pathMutex);
        g_importRoot = chars ? chars : "";
    }
    if (chars) env->ReleaseStringUTFChars(importRoot, chars);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeValidateImport(
    JNIEnv* env, jclass, jstring rootPath) {
    const char* chars = rootPath ? env->GetStringUTFChars(rootPath, nullptr) : nullptr;
    std::string root = chars ? chars : "";
    if (chars) env->ReleaseStringUTFChars(rootPath, chars);

    std::string error;
    fldata::Vfs vfs(root);
    if (vfs.empty()) {
        error = "Import directory is missing or unreadable";
    } else {
        const char* required[] = {
            "DATA/initialworld.ini",
            "DATA/SHIPS/shiparch.ini",
            "EXE/freelancer.ini",
            "DATA/SHIPS/BORDER_WORLD/BW_FIGHTER/bw_fighter.cmp",
            "DATA/SHIPS/BORDER_WORLD/bw_ships.mat",
        };
        for (const char* path : required) {
            if (!vfs.exists(path)) {
                if (!error.empty()) error += "; ";
                error += std::string("missing ") + path;
            }
        }
        if (error.empty()) {
            for (const char* iniPath : {"DATA/initialworld.ini", "DATA/SHIPS/shiparch.ini"}) {
                std::string bytes, readError;
                if (!vfs.readFile(iniPath, bytes, &readError)) {
                    error = std::string("cannot read ") + iniPath + ": " + readError;
                    break;
                }
                fldata::IniDocument doc = fldata::IniDocument::parse(bytes);
                if (!doc.diagnostics().empty()) {
                    const fldata::IniDiagnostic& d = doc.diagnostics().front();
                    error = std::string("failed to parse ") + iniPath + " at line " +
                            std::to_string(d.line) + ": " + d.message;
                    break;
                }
                if (doc.sections().empty()) {
                    error = std::string("failed to parse ") + iniPath + ": no sections";
                    break;
                }
            }
        }
    }
    return env->NewStringUTF(error.c_str());
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeSetInput(JNIEnv*, jclass,
                                                        jfloat steerX, jfloat steerY, jfloat throttle) {
    auto clampf = [](float v) { return std::max(-1.0f, std::min(1.0f, v)); };
    if (g_paused.load()) {
        g_inputSteerX.store(0.0f);
        g_inputSteerY.store(0.0f);
        g_inputThrottle.store(0.0f);
        return;
    }
    const auto s = settingsCopy();
    g_inputSteerX.store(clampf(steerX * s.touchSensitivity));
    g_inputSteerY.store(clampf(steerY * s.touchSensitivity * (s.invertY ? -1.0f : 1.0f)));
    g_inputThrottle.store(clampf(throttle));
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetFlightInfo(JNIEnv* env, jclass) {
    std::string info;
    {
        std::lock_guard<std::mutex> lock(g_infoMutex);
        info = g_flightInfo;
    }
    return env->NewStringUTF(info.c_str());
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeCycleTarget(JNIEnv*, jclass) {
    g_cmdTarget.store(true);
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeSetFire(JNIEnv*, jclass, jboolean held) {
    g_fireHeld.store(held == JNI_TRUE);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetCombatInfo(JNIEnv* env, jclass) {
    std::string info;
    {
        std::lock_guard<std::mutex> lock(g_infoMutex);
        info = g_combatInfo;
    }
    return env->NewStringUTF(info.c_str());
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeRequestDock(JNIEnv*, jclass) {
    g_cmdDock.store(true);
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeRequestJump(JNIEnv*, jclass) {
    g_cmdJump.store(true);
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeRequestTradelane(JNIEnv*, jclass) {
    g_cmdTradelane.store(true);
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeSetDevNearGate(JNIEnv*, jclass) {
    g_devNearGate.store(true);
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeSetDevNearLane(JNIEnv*, jclass) {
    g_devNearLane.store(true);
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeRequestLaunch(JNIEnv*, jclass) {
    g_cmdLaunch.store(true);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetDeathInfo(JNIEnv* env, jclass) {
    std::string info;
    {
        std::lock_guard<std::mutex> lock(g_infoMutex);
        info = g_deathInfo;
    }
    return env->NewStringUTF(info.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetTargetInfo(JNIEnv* env, jclass) {
    std::string info;
    {
        std::lock_guard<std::mutex> lock(g_infoMutex);
        info = g_targetInfo;
    }
    return env->NewStringUTF(info.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetBaseInfo(JNIEnv* env, jclass) {
    std::string info;
    {
        std::lock_guard<std::mutex> lock(g_infoMutex);
        info = g_baseInfo;
    }
    return env->NewStringUTF(info.c_str());
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeSetSavePath(JNIEnv* env, jclass,
                                                            jstring path) {
    const char* chars = path ? env->GetStringUTFChars(path, nullptr) : nullptr;
    {
        std::lock_guard<std::mutex> lock(g_pathMutex);
        g_savePath = chars ? chars : "";
    }
    if (chars) env->ReleaseStringUTFChars(path, chars);
    std::string settingsPath = settingsFilePath();
    if (settingsPath.empty()) return;
    // Migrate legacy audio settings embedded in a v7 save only when no settings file exists yet.
    bool existed = std::ifstream(settingsPath).good();
    fldata::settings::LoadResult loaded = fldata::settings::loadFile(settingsPath);
    if (!existed) {
        std::ifstream saveIn(saveFilePath(), std::ios::binary);
        if (saveIn) {
            std::ostringstream ss;
            ss << saveIn.rdbuf();
            fldata::trade::PlayerState legacy;
            if (fldata::trade::parseSave(ss.str(), legacy)) {
                loaded.value.masterVolume = legacy.audioVolume;
                loaded.value.muted = legacy.audioMuted;
                fldata::settings::saveFile(settingsPath, loaded.value);
            }
        } else {
            fldata::settings::saveFile(settingsPath, loaded.value);
        }
    }
    {
        std::lock_guard<std::mutex> lock(g_settingsMutex);
        g_settings = loaded.value;
        g_settingsNotice = loaded.notice;
    }
    applySettingsLive(loaded.value);
    g_graphicsDirty.store(true);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetSettings(JNIEnv* env, jclass) {
    std::string text;
    {
        std::lock_guard<std::mutex> lock(g_settingsMutex);
        text = fldata::settings::serialize(g_settings);
    }
    return env->NewStringUTF(text.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetSettingsNotice(JNIEnv* env, jclass) {
    std::string notice;
    {
        std::lock_guard<std::mutex> lock(g_settingsMutex);
        notice = g_settingsNotice;
    }
    return env->NewStringUTF(notice.c_str());
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_freelancer_android_MainActivity_nativeSetSetting(JNIEnv* env, jclass, jstring key, jstring value) {
    const char* k = key ? env->GetStringUTFChars(key, nullptr) : nullptr;
    const char* v = value ? env->GetStringUTFChars(value, nullptr) : nullptr;
    std::string ks = k ? k : "";
    std::string vs = v ? v : "";
    if (k) env->ReleaseStringUTFChars(key, k);
    if (v) env->ReleaseStringUTFChars(value, v);
    std::string path = settingsFilePath();
    std::lock_guard<std::mutex> lock(g_settingsMutex);
    std::string text = fldata::settings::serialize(g_settings);
    std::string prefix = ks + "=";
    size_t pos = text.find(prefix);
    if (pos != std::string::npos && (pos == 0 || text[pos - 1] == '\n')) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        text.replace(pos, end - pos, prefix + vs);
    } else {
        if (!text.empty() && text.back() != '\n') text.push_back('\n');
        text += prefix + vs + "\n";
    }
    fldata::settings::LoadResult parsed = fldata::settings::parse(text);
    if (parsed.reset) {
        g_settingsNotice = parsed.notice;
        return JNI_FALSE;
    }
    g_settings = parsed.value;
    if (ks == "left_handed") fldata::settings::applyHandedness(g_settings, g_settings.leftHanded);
    if (ks == "layout_custom" && !g_settings.layoutCustom) {
        fldata::settings::applyHandedness(g_settings, g_settings.leftHanded);
    }
    if (!path.empty()) fldata::settings::saveFile(path, g_settings);
    applySettingsLive(g_settings);
    if (ks == "render_scale" || ks == "msaa") g_graphicsDirty.store(true);
    return JNI_TRUE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeResetSettings(JNIEnv*, jclass) {
    std::string path = settingsFilePath();
    fldata::settings::Settings fresh = fldata::settings::defaults();
    if (!path.empty()) fldata::settings::resetFile(path);
    {
        std::lock_guard<std::mutex> lock(g_settingsMutex);
        g_settings = fresh;
        g_settingsNotice.clear();
    }
    applySettingsLive(fresh);
    g_graphicsDirty.store(true);
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeResetNewGame(JNIEnv*, jclass) {
    // Reset trade state and remove the save file; settings.txt is untouched.
    std::string path = saveFilePath();
    if (!path.empty()) std::remove(path.c_str());
    {
        std::lock_guard<std::mutex> lock(g_tradeMutex);
        g_playerState = fldata::trade::PlayerState{};
        g_playerState.credits = 2000;
        g_playerState.system = "Li01";
        g_playerState.reputation = g_factions.startingReputation();
        g_tradeNotice = "New game started";
    }
    g_newGameRequested.store(true);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetTradeSummary(JNIEnv* env, jclass) {
    std::string text;
    {
        std::lock_guard<std::mutex> lock(g_tradeMutex);
        std::ostringstream ss;
        ss << "Credits: $" << g_playerState.credits << "   Cargo: "
           << fldata::trade::cargoUsed(g_playerState) << "/" << g_cargoCapacity;
        if (!g_dockedBase.empty()) {
            std::string f = g_factions.baseFactionFor(g_dockedBase);
            if (!f.empty()) {
                char rbuf[128];
                std::snprintf(rbuf, sizeof(rbuf),
                              "   |   %s %s rep=%+.2f  prices x%.2f (1 - 0.15*rep)",
                              resolveNickname(f).c_str(),
                              attitudeLabel(g_factions.attitude(repForLocked(f))),
                              repForLocked(f), priceMultiplierForBaseLocked(g_dockedBase));
                ss << rbuf;
            }
        }
        if (!g_tradeNotice.empty()) ss << "\n" << g_tradeNotice;
        text = ss.str();
    }
    return env->NewStringUTF(text.c_str());
}

extern "C" JNIEXPORT jint JNICALL
Java_com_freelancer_android_MainActivity_nativeGetMarketVersion(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(g_tradeMutex);
    return g_marketVersion;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetMarketData(JNIEnv* env, jclass) {
    std::string text;
    {
        std::lock_guard<std::mutex> lock(g_tradeMutex);
        std::ostringstream ss;
        if (g_market.empty()) {
            ss << "No market data";
        } else {
            const float pm = priceMultiplierForBaseLocked(g_marketBase);
            for (size_t i = 0; i < g_market.size(); ++i) {
                const auto& c = g_market[i];
                if (i) ss << "\n";
                const int unitPrice = static_cast<int>(std::llround(c.price * pm));
                ss << i << "|" << resolveCommodityDisplay(c.idsName, c.nickname) << "|"
                   << c.nickname << "|" << unitPrice << "|"
                   << (c.baseSells ? 1 : 0) << "|" << (c.baseBuys ? 1 : 0) << "|"
                   << fldata::trade::cargoQty(g_playerState, c.nickname);
            }
        }
        text = ss.str();
    }
    return env->NewStringUTF(text.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeTrade(JNIEnv* env, jclass, jint index,
                                                     jint qty, jboolean buyGoods) {
    std::string message;
    {
        std::lock_guard<std::mutex> lock(g_tradeMutex);
        if (index < 0 || index >= static_cast<int>(g_market.size())) {
            message = "No commodity market data.";
        } else {
            const auto& c = g_market[index];
            const float pm = priceMultiplierForBaseLocked(g_marketBase);
            fldata::trade::TradeResult r =
                buyGoods ? fldata::trade::buy(g_playerState, g_market, g_cargoCapacity, index, qty,
                                             pm)
                         : fldata::trade::sell(g_playerState, g_market, index, qty, pm);
            if (r.error == fldata::trade::TradeError::None) {
                std::string baseFaction = g_factions.baseFactionFor(g_marketBase);
                if (!baseFaction.empty() && r.qty > 0) {
                    // +0.001 rep per unit bought or sold, with empathy propagation.
                    applyRepDeltaLocked(baseFaction,
                                        fldata::faction::kTradeRepPerUnit *
                                            static_cast<float>(r.qty));
                }
                bool saved = savePlayerStateLocked();
                std::ostringstream ss;
                const std::string goodName = resolveCommodityDisplay(c.idsName, c.nickname);
                if (buyGoods) {
                    ss << "Bought " << r.qty << " " << goodName << " for $" << (-r.delta);
                } else {
                    ss << "Sold " << r.qty << " " << goodName << " for $" << r.delta;
                }
                if (!saved) ss << " (save failed)";
                message = ss.str();
            } else {
                message = fldata::trade::tradeErrorText(r.error);
            }
            g_tradeNotice = message;
            ++g_marketVersion;
        }
    }
    return env->NewStringUTF(message.c_str());
}

extern "C" JNIEXPORT jint JNICALL
Java_com_freelancer_android_MainActivity_nativeGetMissionVersion(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(g_tradeMutex);
    return g_missionVersion;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_freelancer_android_MainActivity_nativeCampaignAction(JNIEnv*, jclass,
                                                              jint action) {
    std::lock_guard<std::mutex> lock(g_tradeMutex);
    if (!g_campaignInitialized) return JNI_FALSE;
    bool ok = true;
    if (action == 1) {
        ok = g_campaignInterpreter.dispatch("CharSelect", "juni", "Bar",
                                            g_campaignDockBase);
    } else if (action == 2) {
        ok = g_campaignInterpreter.presentOffer();
    } else if (action == 3) {
        ok = g_campaignInterpreter.dispatch("PopUpDialogClose", "CLOSE");
    } else if (action == 4) {
        ok = g_campaignInterpreter.dispatch("MsnResponse", "accept");
    } else if (action == 5) {
        ok = g_campaignInterpreter.dispatch("MsnResponse", "reject");
    } else {
        ok = false;
    }
    campaignSaveLocked();
    if (ok) {
        const auto& cue = g_campaignInterpreter.cue();
        LOGI("campaign: action=%d objective=%s cue=%s/%s", action,
             g_campaignInterpreter.currentObjective().c_str(), cue.kind.c_str(),
             cue.speaker.c_str());
    }
    return ok ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetCampaignInfo(JNIEnv* env, jclass) {
    std::lock_guard<std::mutex> lock(g_tradeMutex);
    std::string text = "STORY M01A: ";
    unsigned stage = g_campaignInterpreter.openingStage();
    if (!g_campaignInterpreter.currentObjective().empty())
        stage = g_campaignInterpreter.openingStage();
    else if (g_playerState.campaignStage > 0)
        stage = static_cast<unsigned>(g_playerState.campaignStage);
    if (fldata::campaign::openingComplete(stage)) {
        text += "opening complete (sandbox continues in the Job Board).";
    } else {
        const auto& obj = fldata::campaign::openingObjective(stage);
        std::string objective = resolveResourceName(obj.textId, obj.fallback);
        text += "objective " + std::to_string(stage + 1) + "/4 - " + objective;
    }
    return env->NewStringUTF(text.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetCampaignDialogue(JNIEnv* env, jclass) {
    std::lock_guard<std::mutex> lock(g_tradeMutex);
    const auto& cue = g_campaignInterpreter.cue();
    if (cue.kind.empty()) return env->NewStringUTF("");
    std::string title = cue.titleId >= 0
                            ? resolveResourceName(cue.titleId, "")
                            : std::string();
    std::string body = cue.textId >= 0
                           ? resolveResourceName(cue.textId, "")
                           : std::string();
    std::string out = cue.kind + "|" + cue.speaker + "|" + title + "|" + body;
    return env->NewStringUTF(out.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetCampaignActions(JNIEnv* env, jclass) {
    std::lock_guard<std::mutex> lock(g_tradeMutex);
    auto specs = g_campaignInterpreter.actionSpecs();
    std::string out;
    for (const auto& s : specs) {
        if (!out.empty()) out += "\n";
        out += s;
    }
    return env->NewStringUTF(out.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetMissionSummary(JNIEnv* env, jclass) {
    std::string text;
    {
        std::lock_guard<std::mutex> lock(g_tradeMutex);
        std::ostringstream ss;
        ss << "JOB BOARD - " << resolveNickname("Li01_08_base") << " (Li01_08_base) | "
           << resolveNickname("Li01") << "\n";
        const auto& m = g_playerState.mission;
        if (m.active) {
            ss << "ACTIVE: " << localizeNicknames(m.title) << " [" << m.progress << "/"
               << m.targetCount << "] reward $" << m.reward << "\n";
            if (m.kind == fldata::mission::Courier) {
                ss << "Objective: dock at " << localizeNicknames(m.targetBase) << "\n";
            } else {
                ss << "Objective: destroy marked NPC TARGET:" << localizeNicknames(m.targetName)
                   << " in " << localizeNicknames(m.system) << "\n";
            }
        } else if (g_missionBoardOpen) {
            ss << "No active mission. Pick a contract below.\n";
        } else {
            ss << "Dock at " << resolveNickname("Li01_08_base") << " to view contracts.\n";
        }
        if (!g_missionNotice.empty()) ss << localizeNicknames(g_missionNotice) << "\n";
        text = ss.str();
    }
    return env->NewStringUTF(text.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetMissionData(JNIEnv* env, jclass) {
    std::string text;
    {
        std::lock_guard<std::mutex> lock(g_tradeMutex);
        std::ostringstream ss;
        if (g_playerState.mission.active && g_missionBoardOpen) {
            ss << "0|Abandon active mission||0|ABANDON|1";
        } else if (g_missionBoardOpen) {
            for (size_t i = 0; i < g_missionOffers.size(); ++i) {
                const auto& o = g_missionOffers[i];
                if (i) ss << "\n";
                ss << i << "|" << localizeNicknames(o.title) << "|"
                   << localizeNicknames(o.description) << "|" << o.reward << "|ACCEPT|0";
            }
        }
        text = ss.str();
    }
    return env->NewStringUTF(text.c_str());
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeMissionAction(JNIEnv*, jclass, jint action,
                                                              jint index) {
    std::lock_guard<std::mutex> lock(g_tradeMutex);
    g_pendingMissionAction = action;
    g_pendingMissionOffer = index;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_freelancer_android_MainActivity_nativeGetDealerVersion(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(g_tradeMutex);
    return g_dealerVersion;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetDealerInfo(JNIEnv* env, jclass) {
    std::string text;
    {
        std::lock_guard<std::mutex> lock(g_tradeMutex);
        std::ostringstream ss;
        const auto& p = g_npcCatalog.player;
        ss << "SHIP " << (p.nickname.empty() ? g_playerState.shipNick : p.nickname)
           << "  HULL " << static_cast<int>(g_playerState.hull + 0.5f) << "/"
           << static_cast<int>(p.hitPts + 0.5f)
           << "  SHIELD " << static_cast<int>(g_playerState.shield + 0.5f) << "/"
           << static_cast<int>(p.shield.maxCapacity + 0.5f)
           << "  GUN " << p.weapon.nickname << " DMG "
           << static_cast<int>(p.weapon.damage * p.gunCount + 0.5f)
           << "  CARGO " << fldata::trade::cargoUsed(g_playerState) << "/" << g_cargoCapacity;
        if (!g_dealerNotice.empty()) ss << "\n" << g_dealerNotice;
        text = ss.str();
    }
    return env->NewStringUTF(text.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetDealerData(JNIEnv* env, jclass, jint mode) {
    std::string text;
    {
        std::lock_guard<std::mutex> lock(g_tradeMutex);
        std::ostringstream ss;
        int usedCargo = fldata::trade::cargoUsed(g_playerState);
        const float pm = priceMultiplierForBaseLocked(g_dealerBase);
        if (mode == 0) {
            for (size_t i = 0; i < g_shipOffers.size(); ++i) {
                const auto& s = g_shipOffers[i];
                if (i) ss << "\n";
                const int listPrice = static_cast<int>(std::llround(s.price * pm));
                const int net = fldata::dealer::shipPurchaseCost(listPrice, g_shipTradeInValue);
                bool canBuy = g_playerState.credits >= net && usedCargo <= s.holdSize;
                ss << i << "|" << resolveResourceName(s.idsName, s.shipNick) << "|"
                   << "HULL " << s.maxHull << "  HOLD " << s.holdSize << "  SHIELD "
                   << (s.shieldNick.empty() ? std::string("none") : s.shieldNick)
                   << "  PKG " << s.package << "  LIST $" << listPrice
                   << "  TRADE-IN $" << g_shipTradeInValue << "|" << net << "|"
                   << (canBuy ? 1 : 0) << "|BUY|1";
            }
        } else if (mode == 1) {
            for (size_t i = 0; i < g_equipOffers.size(); ++i) {
                const auto& e = g_equipOffers[i];
                if (i) ss << "\n";
                const int price = static_cast<int>(std::llround(e.price * pm));
                bool canBuy = g_playerState.credits >= price;
                ss << i << "|" << resolveResourceName(e.idsName, e.nickname) << "|";
                if (e.kind == fldata::dealer::EquipOffer::Kind::Gun) {
                    ss << "GUN  DMG " << static_cast<int>(e.gun.damage + 0.5f) << "  REFIRE "
                       << static_cast<int>(e.gun.refireDelay * 1000.0f + 0.5f) << "ms";
                } else {
                    ss << "SHIELD  CAP " << static_cast<int>(e.shield.maxCapacity + 0.5f)
                       << "  REGEN " << static_cast<int>(e.shield.regenRate + 0.5f);
                }
                ss << "|" << price << "|" << (canBuy ? 1 : 0) << "|BUY+MOUNT|2";
            }
            float maxHull = g_npcCatalog.player.hitPts;
            float maxShield = g_npcCatalog.player.shield.maxCapacity;
            float missingHull = std::max(0.0f, maxHull - g_playerState.hull);
            float missingShield = std::max(0.0f, maxShield - g_playerState.shield);
            int kits = fldata::dealer::repairKitCount(missingHull, missingShield);
            int cost = kits * static_cast<int>(std::llround(g_repairKitPrice * pm));
            bool canRepair = kits > 0 && g_playerState.credits >= cost;
            if (!ss.str().empty()) ss << "\n";
            ss << "-1|REPAIR HULL/SHIELD|MISSING HULL " << static_cast<int>(missingHull + 0.5f)
               << "  SHIELD " << static_cast<int>(missingShield + 0.5f) << "  KITS " << kits
               << "|" << cost << "|" << (canRepair ? 1 : 0) << "|REPAIR|3";
            auto emitSell = [&](fldata::dealer::EquipOffer::Kind kind, const std::string& nick,
                                int rowIndex, int actionCode, const char* label) {
                if (nick.empty()) return;
                if (kind == fldata::dealer::EquipOffer::Kind::Shield &&
                    lowerAscii(nick) == lowerAscii(g_shipStockShieldNick)) {
                    return;
                }
                for (const auto& e : g_equipOffers) {
                    if (e.kind != kind || lowerAscii(e.nickname) != lowerAscii(nick)) continue;
                    ss << "\n" << rowIndex << "|SELL "
                       << resolveResourceName(e.idsName, e.nickname) << "|" << label << " "
                       << "sell price|" << fldata::dealer::equipSellValue(e.price)
                       << "|1|SELL|" << actionCode;
                    return;
                }
            };
            emitSell(fldata::dealer::EquipOffer::Kind::Gun, g_playerState.gunNick, -2, 4,
                     "MOUNTED GUN");
            emitSell(fldata::dealer::EquipOffer::Kind::Shield, g_playerState.shieldNick, -3, 5,
                     "MOUNTED SHIELD");
        }
        text = ss.str();
    }
    return env->NewStringUTF(text.c_str());
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeDealerAction(JNIEnv*, jclass, jint action,
                                                             jint index) {
    std::lock_guard<std::mutex> lock(g_tradeMutex);
    g_pendingDealerAction = action;
    g_pendingDealerIndex = index;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_freelancer_android_MainActivity_nativeGetDockPhase(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(g_infoMutex);
    return g_dockPhase;
}

extern "C" JNIEXPORT jfloatArray JNICALL
Java_com_freelancer_android_MainActivity_nativeGetTargetScreen(JNIEnv* env, jclass) {
    float values[5];
    {
        std::lock_guard<std::mutex> lock(g_infoMutex);
        std::memcpy(values, g_targetScreen, sizeof(values));
    }
    jfloatArray out = env->NewFloatArray(5);
    if (out) env->SetFloatArrayRegion(out, 0, 5, values);
    return out;
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeSetMapOpen(JNIEnv*, jclass, jboolean open) {
    g_mapOpen.store(open == JNI_TRUE);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetMapData(JNIEnv* env, jclass, jint mode) {
    std::string text;
    {
        std::lock_guard<std::mutex> lock(g_mapMutex);
        if (mode == 0) {
            text = g_mapSystemSnapshot;
        } else if (!g_mapUniverseSnapshot.empty()) {
            text = "U|" + g_mapCurrentNick + "\n" + g_mapUniverseSnapshot;
        }
    }
    return env->NewStringUTF(text.c_str());
}

extern "C" JNIEXPORT void JNICALL
Java_com_freelancer_android_MainActivity_nativeMapSetTarget(JNIEnv*, jclass, jint index) {
    g_mapTargetRequest.store(index);
}

extern "C" JNIEXPORT jint JNICALL
Java_com_freelancer_android_MainActivity_nativeGetTargetAttitude(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(g_infoMutex);
    return g_targetAttitude;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_freelancer_android_MainActivity_nativeGetReputationVersion(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(g_tradeMutex);
    return g_repVersion;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetReputationData(JNIEnv* env, jclass) {
    std::string text;
    {
        std::lock_guard<std::mutex> lock(g_tradeMutex);
        std::ostringstream ss;
        for (const auto& f : g_factions.factions) {
            const float rep = repForLocked(f.nickname);
            ss << f.nickname << "|" << resolveNickname(f.nickname) << "|"
               << attitudeLabel(g_factions.attitude(rep)) << "|" << rep << "|"
               << f.legality << "\n";
        }
        text = ss.str();
    }
    return env->NewStringUTF(text.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetBarInfo(JNIEnv* env, jclass) {
    std::string text;
    {
        std::lock_guard<std::mutex> lock(g_tradeMutex);
        std::string faction = g_factions.baseFactionFor(g_dockedBase);
        if (g_dockedBase.empty() || faction.empty()) {
            text = "BAR: dock at a base to see bribe offers.";
        } else {
            const float rep = repForLocked(faction);
            const auto att = g_factions.attitude(rep);
            std::ostringstream ss;
            if (!g_barNotice.empty()) ss << g_barNotice << "\n";
            ss << "BAR: Bribe " << resolveNickname(faction) << " (+0.10 rep) - $"
               << fldata::faction::bribeCost(rep) << " | " << attitudeLabel(att)
               << " rep=" << std::showpos << rep << std::noshowpos;
            if (rep >= fldata::faction::kRepMax - 0.001f) ss << " (maxed)";
            text = ss.str();
        }
    }
    return env->NewStringUTF(text.c_str());
}

static std::string requestBribeFactionLocked(const std::string& faction) {
    std::string message;
    if (faction.empty() || g_dockedBase.empty()) {
        message = "Not docked at a faction base.";
    } else if (!g_factions.find(faction)) {
        message = "Unknown faction.";
    } else {
        const std::string name = resolveNickname(faction);
        const float rep = repForLocked(faction);
        if (rep >= fldata::faction::kRepMax - 0.001f) {
            message = "Reputation with " + name + " is already maxed.";
        } else {
            const long long cost = fldata::faction::bribeCost(rep);
            if (g_playerState.credits < cost) {
                message = "Need $" + std::to_string(cost) + " for bribe; have $" +
                          std::to_string(g_playerState.credits);
            } else {
                g_playerState.credits -= cost;
                applyRepDeltaLocked(faction, fldata::faction::kBribeDelta);
                std::ostringstream ss;
                ss << "Bribed " << name << ": reputation " << std::showpos
                   << fldata::faction::kBribeDelta << std::noshowpos << " (-$" << cost
                   << ")";
                message = ss.str();
                savePlayerStateLocked();
                ++g_marketVersion;
                ++g_dealerVersion;
                ++g_barVersion;
            }
        }
        g_barNotice = message;
    }
    return message;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeRequestBribe(JNIEnv* env, jclass) {
    std::string message;
    {
        std::lock_guard<std::mutex> lock(g_tradeMutex);
        std::string faction = g_factions.baseFactionFor(g_dockedBase);
        message = requestBribeFactionLocked(faction);
    }
    return env->NewStringUTF(message.c_str());
}

static void replaceAll(std::string& s, const std::string& from, const std::string& to) {
    for (size_t pos = s.find(from); pos != std::string::npos; pos = s.find(from, pos + to.size()))
        s.replace(pos, from.size(), to);
}

static std::string formatBribeText(std::string text, const std::string& factionName,
                                   long long cost) {
    replaceAll(text, "%F0v1", factionName);
    replaceAll(text, "%F1v1", "other factions");
    replaceAll(text, "%F2v1", "other factions");
    replaceAll(text, "%F3v1", "other factions");
    replaceAll(text, "%d0", std::to_string(cost));
    return text;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_freelancer_android_MainActivity_nativeGetBarVersion(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(g_tradeMutex);
    return g_barVersion;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeGetBarNpcs(JNIEnv* env, jclass) {
    std::string text;
    {
        std::lock_guard<std::mutex> lock(g_tradeMutex);
        for (size_t i = 0; i < g_barNpcs.size(); ++i) {
            const auto& npc = g_barNpcs[i];
            if (i) text.push_back('\x1e');
            text += npc.nickname + std::string(1, '\x1f') + npc.name + std::string(1, '\x1f') +
                    resolveNickname(npc.affiliation) + std::string(1, '\x1f') +
                    (npc.offersMissions ? "1" : "0") + std::string(1, '\x1f') +
                    npc.missionType + std::string(1, '\x1f') + npc.rumor;
            for (const auto& b : npc.bribes) {
                const float rep = repForLocked(b.faction);
                const long long cost = fldata::faction::bribeCost(rep);
                text.push_back('\x1d');
                text += b.faction + std::string(1, '\x1c') + resolveNickname(b.faction) +
                        std::string(1, '\x1c') + std::to_string(cost) +
                        std::string(1, '\x1c') +
                        formatBribeText(b.text, resolveNickname(b.faction), cost);
            }
        }
        if (!g_barNotice.empty()) {
            text += std::string(1, '\x1e') + "NOTICE" + std::string(1, '\x1f') +
                    g_barNotice;
        }
    }
    return env->NewStringUTF(text.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_freelancer_android_MainActivity_nativeRequestBribeFaction(
    JNIEnv* env, jclass, jstring faction) {
    std::string message;
    if (faction) {
        const char* chars = env->GetStringUTFChars(faction, nullptr);
        std::string fac = chars ? chars : "";
        if (chars) env->ReleaseStringUTFChars(faction, chars);
        std::lock_guard<std::mutex> lock(g_tradeMutex);
        message = requestBribeFactionLocked(fac);
    } else {
        message = "No faction selected.";
    }
    return env->NewStringUTF(message.c_str());
}
