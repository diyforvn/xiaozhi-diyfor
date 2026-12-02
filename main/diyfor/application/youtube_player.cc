#include "youtube_player.h"
#include "media_library.h"
#include "mcp_server.h"

#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>
#include <memory>
#include <string>

#include "board.h"
#include "settings.h"

#define TAG "YoutubePlayer"

namespace {

constexpr const char* kDefaultYtUrl = "http://192.168.1.236:8099";
constexpr int kYtPollIntervalMs = 2000;
constexpr int kYtMaxPolls = 90;                                  // ~3 phut
constexpr size_t kYtMaxFileBytes = 4 * 1024 * 1024 - 16 * 1024;  // kPerTrackCapacity - du phong

std::atomic<uint32_t> g_yt_generation{0};   // tang len de huy cac lan tai dang cho
std::atomic<int> g_yt_active{0};            // so task tai dang chay

struct YtArgs {
    std::string query;
    uint32_t generation;
};

struct YtReply {
    std::string state, job, id, title, url, error;
    int size = 0;
};

std::string UrlEncode(const std::string& in) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : in) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            out += (char)c;
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}

// GET mot URL, doc het body (nho). Tra ve false neu khong ket noi/doc duoc.
bool HttpGetText(const std::string& url, std::string& body) {
    auto http = Board::GetInstance().GetNetwork()->CreateHttp(4);
    if (!http->Open("GET", url)) {
        return false;
    }
    auto status = http->GetStatusCode();
    if (!status) {
        http->Close();
        return false;
    }
    char chunk[512];
    while (true) {
        auto n = http->Read(chunk, sizeof(chunk));
        if (!n || *n < 0) {
            http->Close();
            return false;
        }
        if (*n == 0) break;
        body.append(chunk, (size_t)*n);
        if (body.size() > 8192) break;
    }
    http->Close();
    return true;
}

bool ParseYtReply(const std::string& body, YtReply& r) {
    cJSON* root = cJSON_Parse(body.c_str());
    if (!root) return false;
    auto str = [&](const char* key) {
        cJSON* v = cJSON_GetObjectItem(root, key);
        return cJSON_IsString(v) ? std::string(v->valuestring) : std::string();
    };
    r.state = str("status");
    r.job = str("job");
    r.id = str("id");
    r.title = str("title");
    r.url = str("url");
    r.error = str("error");
    if (r.error.empty()) r.error = str("detail");   // loi tu FastAPI: {"detail": "..."}
    cJSON* sz = cJSON_GetObjectItem(root, "size_bytes");
    if (cJSON_IsNumber(sz)) r.size = sz->valueint;
    cJSON_Delete(root);
    return true;
}

// Tra ve chuoi rong neu thanh cong (hoac bi huy), nguoc lai la mo ta loi.
std::string RunYoutubeFetch(const std::string& query, uint32_t generation) {
    Settings settings("story", false);
    std::string base = settings.GetString("yt_url", kDefaultYtUrl);
    std::string token = settings.GetString("yt_token", "");
    while (!base.empty() && base.back() == '/') base.pop_back();
    if (base.empty()) return "chua cau hinh yt_url";
    std::string auth = token.empty() ? "" : "&token=" + UrlEncode(token);

    std::string body;
    if (!HttpGetText(base + "/prepare?q=" + UrlEncode(query) + auth, body)) {
        return "khong ket noi duoc server nhac " + base;
    }
    YtReply reply;
    if (!ParseYtReply(body, reply)) return "phan hoi /prepare khong hop le";
    if (reply.state.empty()) return reply.error.empty() ? "server tu choi yeu cau" : reply.error;

    for (int i = 0; reply.state != "ready"; i++) {
        if (g_yt_generation.load() != generation) return "";   // da bi huy / thay bang yeu cau moi
        if (reply.state == "error") return reply.error.empty() ? "server bao loi" : reply.error;
        if (i >= kYtMaxPolls) return "het thoi gian cho server tai bai";

        vTaskDelay(pdMS_TO_TICKS(kYtPollIntervalMs));
        body.clear();
        if (!HttpGetText(base + "/job?id=" + UrlEncode(reply.job) + auth, body)) {
            return "mat ket noi khi cho server";
        }
        if (!ParseYtReply(body, reply) || reply.state.empty()) {
            return reply.error.empty() ? "phan hoi /job khong hop le" : reply.error;
        }
    }

    if (g_yt_generation.load() != generation) return "";
    if (reply.url.empty() || reply.id.empty()) return "server khong tra ve URL";
    if (reply.size <= 0 || (size_t)reply.size > kYtMaxFileBytes) {
        return "file MP3 vuot buffer cua thiet bi";
    }

    StoryEntry entry;
    entry.id = "yt_" + reply.id;                      // khoa cache rieng, tai lai bai cu se nhanh
    entry.name = reply.title.empty() ? reply.id : reply.title;
    entry.path = reply.url;                           // URL tuyet doi (BuildUrl giu nguyen)
    entry.category = "youtube";                       // khong lan voi "song" (GitHub) / truyen
    if (!MediaLibrary::GetInstance().Play(entry)) {
        return "MediaLibrary::Play() that bai (het PSRAM?)";
    }
    return "";
}

void YoutubeFetchTask(void* arg) {
    {
        std::unique_ptr<YtArgs> args(static_cast<YtArgs*>(arg));
        std::string error = RunYoutubeFetch(args->query, args->generation);
        if (!error.empty()) {
            ESP_LOGW(TAG, "YouTube '%s': %s", args->query.c_str(), error.c_str());
        }
    }   // args duoc giai phong truoc vTaskDelete
    g_yt_active.fetch_sub(1);
    vTaskDelete(nullptr);
}

}  // namespace

YoutubePlayer& YoutubePlayer::GetInstance() {
    static YoutubePlayer instance;
    return instance;
}

void YoutubePlayer::Initialize() {
    RegisterMcpTools();
}

void YoutubePlayer::RegisterMcpTools() {
    auto& mcp = McpServer::GetInstance();

    mcp.AddTool("self.youtube.play",
        "Play a song ONLINE FROM YOUTUBE. Use this only when the user asks to listen "
        "on YouTube (e.g. \"nghe nhac tren YouTube\", \"mo bai ... tren YouTube\"). "
        "For songs from the built-in GitHub library use self.music.play instead. "
        "Pass `query` with the song title and artist, cleaned up (fix speech-recognition "
        "mistakes, keep Vietnamese diacritics). This call returns immediately; the home "
        "server needs about 10-60 seconds to find and convert the song, then it starts "
        "playing by itself. Tell the user to wait a moment. Songs longer than about "
        "15 minutes are not supported.",
        PropertyList({
            Property("query", kPropertyTypeString)
        }),
        [](const PropertyList& properties) -> ToolResult {
            auto query = properties["query"].value<std::string>();
            if (query.empty()) {
                return std::unexpected("Can truyen query");
            }
            if (g_yt_active.load() >= 2) {
                return std::unexpected("Dang tim/tai bai khac, doi mot chut roi thu lai");
            }
            uint32_t generation = g_yt_generation.fetch_add(1) + 1;   // huy yeu cau cu
            auto* args = new YtArgs{query, generation};
            g_yt_active.fetch_add(1);
            // Stack 8192: http client (khong TLS) + cJSON + std::string.
            BaseType_t ok = xTaskCreatePinnedToCore(YoutubeFetchTask, "yt_fetch", 8192,
                                                    args, 4, nullptr, 0);
            if (ok != pdPASS) {
                g_yt_active.fetch_sub(1);
                delete args;
                return std::unexpected("Khong tao duoc task tai nhac");
            }
            return std::string("Dang tim va tai bai '") + query +
                   "' tu YouTube, se tu phat sau it giay";
        });

    mcp.AddTool("self.youtube.control",
        "Control the song playing from YouTube, cancel a YouTube song that is still "
        "loading, or check its status. `action` must be one of: \"stop\", \"pause\", "
        "\"resume\", \"status\". YouTube, GitHub songs and stories share the same audio "
        "player, so this also pauses/stops whatever is playing.",
        PropertyList({
            Property("action", kPropertyTypeString)
        }),
        [](const PropertyList& properties) -> ToolResult {
            auto& lib = MediaLibrary::GetInstance();
            auto action = properties["action"].value<std::string>();
            if (action == "stop") {
                g_yt_generation.fetch_add(1);   // huy bai YouTube dang tai (neu co)
                lib.Stop();
            } else if (action == "pause") {
                lib.Pause();
            } else if (action == "resume") {
                lib.Resume();
            } else if (action != "status") {
                return std::unexpected(
                    "action khong hop le: " + action + " (chi nhan stop/pause/resume/status)");
            }

            cJSON* json = cJSON_CreateObject();
            const char* state_str = "idle";
            switch (lib.state()) {
                case MediaPlayerState::kBuffering: state_str = "buffering"; break;
                case MediaPlayerState::kPlaying:   state_str = "playing"; break;
                case MediaPlayerState::kPaused:    state_str = "paused"; break;
                case MediaPlayerState::kStopped:   state_str = "stopped"; break;
                case MediaPlayerState::kError:     state_str = "error"; break;
                default: break;
            }
            cJSON_AddStringToObject(json, "state", state_str);
            cJSON_AddStringToObject(json, "current_name", lib.current_name().c_str());
            cJSON_AddBoolToObject(json, "youtube_loading", g_yt_active.load() > 0);
            return json;
        });

    mcp.AddUserOnlyTool("self.youtube.set_server",
        "Set the address and optional token of the YouTube MP3 service "
        "(e.g. url=http://192.168.1.236:8099). Saved in flash (NVS), not in source code.",
        PropertyList({
            Property("url", kPropertyTypeString),
            Property("token", kPropertyTypeString, std::string(""))
        }),
        [](const PropertyList& properties) -> ToolResult {
            auto url = properties["url"].value<std::string>();
            auto token = properties["token"].value<std::string>();
            if (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) {
                return std::unexpected("url phai bat dau bang http:// hoac https://");
            }
            Settings settings("story", true);
            settings.SetString("yt_url", url);
            settings.SetString("yt_token", token);
            return true;
        });
}
