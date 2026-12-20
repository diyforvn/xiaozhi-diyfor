#include "screensaver_manager.h"

#include <esp_http_server.h>
#include <esp_log.h>
#include <cJSON.h>
#include <fcntl.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <mdns.h>
#include <unistd.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>

#if CONFIG_IDF_TARGET_ESP32S3 && CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG_ENABLED
#include <driver/usb_serial_jtag.h>
#endif

#include "application.h"
#include "board.h"
#include "display.h"
#include "mcp_server.h"
#include "pet/battle_session.h"
#include "settings.h"
#include "system_info.h"

static const char* TAG = "ScreensaverMgr";
static constexpr const char* kNvsNamespace = "screensaver";
static constexpr const char* kNvsCfgKey = "cfg";
static constexpr size_t kMaxHttpBodySize = 4096;
static constexpr uint16_t kStudioPort = 8080;
static constexpr TickType_t kHttpCommandTimeout = pdMS_TO_TICKS(8000);

namespace diyfor::screensaver {
namespace {

struct HttpCommandResult {
    HttpCommandResult() : completed(xSemaphoreCreateBinary()) {}
    ~HttpCommandResult() {
        if (completed) {
            vSemaphoreDelete(completed);
        }
    }

    SemaphoreHandle_t completed;
    bool success = false;
    std::string error;
    std::string response;
};

esp_err_t SendJsonError(httpd_req_t* req, const char* status, const char* message) {
    cJSON* root = cJSON_CreateObject();
    if (!root) {
        return ESP_ERR_NO_MEM;
    }
    cJSON_AddStringToObject(root, "error", message);
    char* json = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!json) {
        return ESP_ERR_NO_MEM;
    }

    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "null");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Private-Network", "true");
    esp_err_t result = httpd_resp_sendstr(req, json);
    cJSON_free(json);
    return result;
}

bool ReadJsonBody(httpd_req_t* req, std::string& body) {
    if (req->content_len == 0 || req->content_len > kMaxHttpBodySize) {
        return false;
    }

    body.resize(req->content_len);
    size_t received = 0;
    while (received < body.size()) {
        int count = httpd_req_recv(req, body.data() + received, body.size() - received);
        if (count <= 0) {
            return false;
        }
        received += static_cast<size_t>(count);
    }
    return true;
}

std::shared_ptr<HttpCommandResult> CreateCommandResult() {
    auto result = std::make_shared<HttpCommandResult>();
    return result->completed ? result : nullptr;
}

esp_err_t OptionsHandler(httpd_req_t* req) {
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "null");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Methods", "GET, POST, OPTIONS");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Headers", "Content-Type");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Private-Network", "true");
    httpd_resp_set_hdr(req, "Access-Control-Max-Age", "600");
    return httpd_resp_send(req, nullptr, 0);
}

esp_err_t GetConfigHandler(httpd_req_t* req) {
    std::string json = ConfigToJson(ScreensaverManager::GetInstance().GetConfig());
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "null");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Private-Network", "true");
    return httpd_resp_sendstr(req, json.c_str());
}

esp_err_t UpdateConfigHandler(httpd_req_t* req) {
    std::string body;
    if (!ReadJsonBody(req, body)) {
        return SendJsonError(
            req, req->content_len > kMaxHttpBodySize ? "413 Payload Too Large" : "400 Bad Request",
            "Invalid or oversized JSON body");
    }

    auto result = CreateCommandResult();
    if (!result) {
        return SendJsonError(req, "500 Internal Server Error", "Unable to allocate command result");
    }

    auto& manager = ScreensaverManager::GetInstance();
    Application::GetInstance().Schedule([&manager, body = std::move(body), result]() {
        result->success = manager.UpdateConfigJson(body, &result->error);
        if (result->success) {
            result->response = ConfigToJson(manager.GetConfig());
        }
        xSemaphoreGive(result->completed);
    });

    if (xSemaphoreTake(result->completed, kHttpCommandTimeout) != pdTRUE) {
        return SendJsonError(req, "503 Service Unavailable", "Timed out applying configuration");
    }
    if (!result->success) {
        return SendJsonError(
            req, "400 Bad Request",
            result->error.empty() ? "Invalid screensaver configuration" : result->error.c_str());
    }

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "null");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Private-Network", "true");
    return httpd_resp_sendstr(req, result->response.c_str());
}

esp_err_t ActionHandler(httpd_req_t* req) {
    std::string body;
    if (!ReadJsonBody(req, body)) {
        return SendJsonError(
            req, req->content_len > kMaxHttpBodySize ? "413 Payload Too Large" : "400 Bad Request",
            "Invalid or oversized JSON body");
    }

    cJSON* root = cJSON_Parse(body.c_str());
    cJSON* action_value = root ? cJSON_GetObjectItem(root, "action") : nullptr;
    if (!cJSON_IsString(action_value) || !action_value->valuestring) {
        cJSON_Delete(root);
        return SendJsonError(req, "400 Bad Request", "Missing action");
    }

    std::string action = action_value->valuestring;
    std::string species;
    cJSON* species_value = cJSON_GetObjectItem(root, "species");
    if (cJSON_IsString(species_value) && species_value->valuestring) {
        species = species_value->valuestring;
    }
    int x = 50;
    int y = 50;
    cJSON* x_value = cJSON_GetObjectItem(root, "x");
    cJSON* y_value = cJSON_GetObjectItem(root, "y");
    if (cJSON_IsNumber(x_value))
        x = std::clamp(x_value->valueint, 0, 100);
    if (cJSON_IsNumber(y_value))
        y = std::clamp(y_value->valueint, 0, 100);
    cJSON_Delete(root);

    if (action != "show" && action != "feed" && action != "tease" && action != "add" &&
        action != "remove") {
        return SendJsonError(req, "400 Bad Request", "Unsupported action");
    }

    auto result = CreateCommandResult();
    if (!result) {
        return SendJsonError(req, "500 Internal Server Error", "Unable to allocate command result");
    }

    auto& manager = ScreensaverManager::GetInstance();
    Application::GetInstance().Schedule(
        [&manager, action = std::move(action), species = std::move(species), x, y, result]() {
            result->success =
                action == "show" ? manager.ShowNow() : manager.Interact(action, x, y, species);
            if (!result->success) {
                result->error = "Screensaver action is unavailable in the current state";
            }
            xSemaphoreGive(result->completed);
        });

    if (xSemaphoreTake(result->completed, kHttpCommandTimeout) != pdTRUE) {
        return SendJsonError(req, "503 Service Unavailable", "Timed out applying action");
    }
    if (!result->success) {
        return SendJsonError(req, "409 Conflict", result->error.c_str());
    }

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "null");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Private-Network", "true");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

esp_err_t GetCatalogHandler(httpd_req_t* req) {
    cJSON* root = cJSON_CreateObject();
    cJSON* scenes = cJSON_AddArrayToObject(root, "scenes");
    for (const auto& info : ScreensaverManager::GetInstance().ListAvailableScenes()) {
        cJSON* item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "id", info.id);
        cJSON_AddStringToObject(item, "name", info.display_name);
        cJSON_AddStringToObject(item, "description", info.description);
        cJSON* species_arr = cJSON_AddArrayToObject(item, "species");
        for (const auto& sp : GetSceneSpeciesCatalog(info.id)) {
            cJSON* sp_obj = cJSON_CreateObject();
            cJSON_AddStringToObject(sp_obj, "id", sp.id);
            cJSON_AddStringToObject(sp_obj, "label", sp.label);
            cJSON_AddStringToObject(sp_obj, "name", sp.display_name);
            cJSON_AddNumberToObject(sp_obj, "color", sp.preview_color);
            cJSON_AddItemToArray(species_arr, sp_obj);
        }
        cJSON_AddItemToArray(scenes, item);
    }
    char* json = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!json) {
        return ESP_ERR_NO_MEM;
    }
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "null");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Private-Network", "true");
    esp_err_t res = httpd_resp_sendstr(req, json);
    cJSON_free(json);
    return res;
}

Display* GetRotatableDisplay() {
    Display* display = Board::GetInstance().GetDisplay();
    if (display == nullptr || !display->SupportsGuiOperations() || display->IsMonochrome()) {
        return nullptr;
    }
    return display;
}

esp_err_t GetDisplayRotationHandler(httpd_req_t* req) {
    Display* display = GetRotatableDisplay();
    if (display == nullptr) {
        return SendJsonError(req, "501 Not Implemented", "LCD rotation is not supported");
    }

    char json[32];
    snprintf(json, sizeof(json), "{\"rotation\":%u}",
             static_cast<unsigned>(display->GetRotation()));
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "null");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Private-Network", "true");
    return httpd_resp_sendstr(req, json);
}

esp_err_t SetDisplayRotationHandler(httpd_req_t* req) {
    std::string body;
    if (!ReadJsonBody(req, body)) {
        return SendJsonError(
            req, req->content_len > kMaxHttpBodySize ? "413 Payload Too Large" : "400 Bad Request",
            "Invalid or oversized JSON body");
    }

    cJSON* root = cJSON_Parse(body.c_str());
    cJSON* rotation_value = root ? cJSON_GetObjectItem(root, "rotation") : nullptr;
    if (!cJSON_IsNumber(rotation_value)) {
        cJSON_Delete(root);
        return SendJsonError(req, "400 Bad Request", "Missing numeric rotation");
    }

    const double degrees = rotation_value->valuedouble;
    cJSON_Delete(root);

    DisplayRotation rotation;
    if (degrees == 0) {
        rotation = DisplayRotation::k0;
    } else if (degrees == 90) {
        rotation = DisplayRotation::k90;
    } else if (degrees == 180) {
        rotation = DisplayRotation::k180;
    } else if (degrees == 270) {
        rotation = DisplayRotation::k270;
    } else {
        return SendJsonError(req, "400 Bad Request", "Rotation must be 0, 90, 180, or 270");
    }

    auto result = CreateCommandResult();
    if (!result) {
        return SendJsonError(req, "500 Internal Server Error", "Unable to allocate command result");
    }

    auto& manager = ScreensaverManager::GetInstance();
    Application::GetInstance().Schedule([&manager, rotation, degrees, result]() {
        Display* display = GetRotatableDisplay();
        const bool rotation_changed = display != nullptr && display->GetRotation() != rotation;
        result->success = display != nullptr && display->SetRotation(rotation);
        if (result->success) {
            if (rotation_changed) {
                manager.OnDisplayRotationChanged();
            }
            Settings settings("display", true);
            settings.SetInt("rotation", static_cast<int32_t>(degrees));
            result->response = "{\"rotation\":" + std::to_string(static_cast<int>(degrees)) + "}";
        } else {
            result->error = display == nullptr ? "LCD rotation is not supported"
                                               : "Unable to apply LCD rotation";
        }
        xSemaphoreGive(result->completed);
    });

    if (xSemaphoreTake(result->completed, kHttpCommandTimeout) != pdTRUE) {
        return SendJsonError(req, "503 Service Unavailable", "Timed out applying LCD rotation");
    }
    if (!result->success) {
        return SendJsonError(
            req, "409 Conflict",
            result->error.empty() ? "Unable to apply LCD rotation" : result->error.c_str());
    }

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "null");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Private-Network", "true");
    return httpd_resp_sendstr(req, result->response.c_str());
}


// ---------------------------------------------------------------------------------------------
// Step 2: device identity, pets and arena endpoints
// ---------------------------------------------------------------------------------------------

void SetJsonHeaders(httpd_req_t* req) {
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "null");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Private-Network", "true");
}

esp_err_t SendJsonString(httpd_req_t* req, const std::string& json) {
    SetJsonHeaders(req);
    return httpd_resp_sendstr(req, json.c_str());
}

std::string PrintJson(cJSON* root) {
    char* printed = cJSON_PrintUnformatted(root);
    std::string out = printed ? printed : "{}";
    if (printed) {
        cJSON_free(printed);
    }
    cJSON_Delete(root);
    return out;
}

// Runs fn on the application task and waits for it. Returns nullptr (after sending the HTTP
// error itself) when the command could not be queued or timed out.
std::shared_ptr<HttpCommandResult> RunOnMain(httpd_req_t* req,
                                             std::function<void(HttpCommandResult&)> fn) {
    auto result = CreateCommandResult();
    if (!result) {
        SendJsonError(req, "500 Internal Server Error", "Unable to allocate command result");
        return nullptr;
    }
    Application::GetInstance().Schedule([fn = std::move(fn), result]() {
        fn(*result);
        xSemaphoreGive(result->completed);
    });
    if (xSemaphoreTake(result->completed, kHttpCommandTimeout) != pdTRUE) {
        SendJsonError(req, "503 Service Unavailable", "Timed out applying pet command");
        return nullptr;
    }
    return result;
}

std::string QueryParam(httpd_req_t* req, const char* key) {
    char query[96];
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) != ESP_OK) {
        return "";
    }
    char value[48];
    if (httpd_query_key_value(query, key, value, sizeof(value)) != ESP_OK) {
        return "";
    }
    return value;
}

std::string JsonString(cJSON* root, const char* key) {
    cJSON* v = cJSON_GetObjectItem(root, key);
    return (cJSON_IsString(v) && v->valuestring) ? v->valuestring : "";
}

std::string TrainResultJson(const pet::TrainResult& r) {
    cJSON* o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", r.ok);
    cJSON_AddStringToObject(o, "drill", r.drill.c_str());
    cJSON_AddNumberToObject(o, "xp_gained", r.xp_gained);
    cJSON_AddNumberToObject(o, "stat_gained", r.stat_gained);
    cJSON_AddNumberToObject(o, "levels_gained", r.levels_gained);
    cJSON_AddBoolToObject(o, "leveled_up", r.levels_gained > 0);
    cJSON* skills = cJSON_AddArrayToObject(o, "new_skills");
    for (const auto& id : r.new_skills) {
        cJSON_AddItemToArray(skills, cJSON_CreateString(id.c_str()));
    }
    cJSON* pet_json = cJSON_Parse(pet::PetManager::GetInstance().PetJson(r.pet).c_str());
    if (pet_json) {
        cJSON_AddItemToObject(o, "pet", pet_json);
    }
    return PrintJson(o);
}

std::string MatchOutcomeJson(const pet::MatchOutcome& m) {
    cJSON* o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", m.ok);
    cJSON_AddBoolToObject(o, "won", m.won);
    cJSON_AddNumberToObject(o, "xp_gained", m.xp_gained);
    cJSON_AddNumberToObject(o, "levels_gained", m.levels_gained);
    cJSON_AddBoolToObject(o, "leveled_up", m.levels_gained > 0);
    cJSON* pet_json = cJSON_Parse(pet::PetManager::GetInstance().PetJson(m.pet).c_str());
    if (pet_json) {
        cJSON_AddItemToObject(o, "pet", pet_json);
    }
    return PrintJson(o);
}

esp_err_t GetIdentityHandler(httpd_req_t* req) {
    auto& manager = ScreensaverManager::GetInstance();
    cJSON* o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "device_id", manager.BoardId().c_str());
    cJSON_AddStringToObject(o, "board_name", manager.BoardName().c_str());
    cJSON_AddStringToObject(o, "mdns_host", manager.MdnsHost().c_str());
    cJSON_AddNumberToObject(o, "port", kStudioPort);
    return SendJsonString(req, PrintJson(o));
}

esp_err_t GetPetsHandler(httpd_req_t* req) {
    return SendJsonString(req, pet::PetManager::GetInstance().ListJson());
}

esp_err_t TrainPetHandler(httpd_req_t* req) {
    std::string body;
    if (!ReadJsonBody(req, body)) {
        return SendJsonError(req, "400 Bad Request", "Invalid or oversized JSON body");
    }
    cJSON* root = cJSON_Parse(body.c_str());
    if (!root) {
        return SendJsonError(req, "400 Bad Request", "Invalid JSON");
    }
    std::string uid = JsonString(root, "uid");
    std::string drill = JsonString(root, "drill");
    cJSON_Delete(root);

    auto& manager = ScreensaverManager::GetInstance();
    auto result = RunOnMain(req, [&manager, uid, drill](HttpCommandResult& r) {
        pet::TrainResult t = manager.TrainPet(uid, drill);
        r.success = t.ok;
        r.error = t.error;
        r.response = TrainResultJson(t);
    });
    if (!result) {
        return ESP_OK;
    }
    if (!result->success) {
        return SendJsonError(req, "409 Conflict", result->error.c_str());
    }
    return SendJsonString(req, result->response);
}

esp_err_t ExportPetHandler(httpd_req_t* req) {
    auto& manager = ScreensaverManager::GetInstance();
    std::string json;
    std::string err;
    if (!pet::PetManager::GetInstance().ExportJson(manager.BoardId(), manager.BoardName(),
                                                   QueryParam(req, "uid"), &json, &err)) {
        return SendJsonError(req, "404 Not Found", err.c_str());
    }
    return SendJsonString(req, json);
}

esp_err_t SelectPetHandler(httpd_req_t* req) {
    std::string body;
    if (!ReadJsonBody(req, body)) {
        return SendJsonError(req, "400 Bad Request", "Invalid or oversized JSON body");
    }
    cJSON* root = cJSON_Parse(body.c_str());
    if (!root) {
        return SendJsonError(req, "400 Bad Request", "Invalid JSON");
    }
    std::string uid = JsonString(root, "uid");
    cJSON_Delete(root);

    pet::PetProfile selected;
    std::string err;
    if (!pet::PetManager::GetInstance().SelectChampion(uid, &selected, &err)) {
        return SendJsonError(req, "404 Not Found", err.c_str());
    }
    cJSON* o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", true);
    cJSON_AddStringToObject(o, "active_pet_uid", selected.uid.c_str());
    return SendJsonString(req, PrintJson(o));
}

esp_err_t MatchResultHandler(httpd_req_t* req) {
    std::string body;
    if (!ReadJsonBody(req, body)) {
        return SendJsonError(req, "400 Bad Request", "Invalid or oversized JSON body");
    }
    cJSON* root = cJSON_Parse(body.c_str());
    if (!root) {
        return SendJsonError(req, "400 Bad Request", "Invalid JSON");
    }
    std::string uid = JsonString(root, "uid");
    std::string winner = JsonString(root, "winner_uid");
    std::string opponent = JsonString(root, "opponent_name");
    std::string sig = JsonString(root, "sig");
    cJSON* xp_v = cJSON_GetObjectItem(root, "xp_gained");
    int xp = cJSON_IsNumber(xp_v) ? xp_v->valueint : 0;
    cJSON_Delete(root);
    if (uid.empty() || sig.empty()) {
        return SendJsonError(req, "400 Bad Request", "uid and sig are required");
    }

    auto& manager = ScreensaverManager::GetInstance();
    int status = 400;
    auto result = RunOnMain(req, [&manager, uid, winner, xp, sig, opponent](HttpCommandResult& r) {
        pet::MatchOutcome m = manager.ApplyPetMatch(uid, winner, xp, sig, opponent);
        r.success = m.ok;
        r.error = m.error;
        r.response = m.ok ? MatchOutcomeJson(m) : std::to_string(m.http_status);
    });
    if (!result) {
        return ESP_OK;
    }
    if (!result->success) {
        status = std::atoi(result->response.c_str());
        const char* line = status == 404 ? "404 Not Found"
                           : status == 409 ? "409 Conflict" : "400 Bad Request";
        return SendJsonError(req, line, result->error.c_str());
    }
    return SendJsonString(req, result->response);
}


int JsonInt(cJSON* root, const char* key, int def = 0) {
    cJSON* v = cJSON_GetObjectItem(root, key);
    return cJSON_IsNumber(v) ? v->valueint : def;
}

bool ParseFoe(cJSON* foe, pet::BattleFighter* out, std::string* err) {
    if (!cJSON_IsObject(foe)) {
        *err = "foe object is required";
        return false;
    }
    std::string scene = JsonString(foe, "scene_id");
    std::string species = JsonString(foe, "species_id");
    if (!IsValidSpeciesForScene(scene, species)) {
        *err = "foe scene_id / species_id invalid";
        return false;
    }
    out->scene_id = scene;
    out->species_id = species;
    out->color = pet::SpeciesColor(scene, species);
    out->name = pet::ToAscii(JsonString(foe, "name"), 16);
    if (out->name.empty()) {
        out->name = pet::SpeciesLabel(scene, species);
    }
    out->owner = pet::ToAscii(JsonString(foe, "owner"), 14);
    out->level = std::clamp(JsonInt(foe, "level", 1), 1, pet::kMaxLevel);
    out->hp_max = std::clamp(JsonInt(foe, "hp_max", 100), 1, 9999);
    out->hp = out->hp_max;
    return true;
}

esp_err_t BattleStartHandler(httpd_req_t* req) {
    std::string body;
    if (!ReadJsonBody(req, body)) {
        return SendJsonError(req, "400 Bad Request", "Invalid or oversized JSON body");
    }
    cJSON* root = cJSON_Parse(body.c_str());
    if (!root) {
        return SendJsonError(req, "400 Bad Request", "Invalid JSON");
    }
    auto& manager = ScreensaverManager::GetInstance();
    const std::string uid = JsonString(root, "uid");
    pet::PetProfile mine;
    if (uid.empty() || !pet::PetManager::GetInstance().GetPet(uid, &mine) || mine.uid != uid) {
        cJSON_Delete(root);
        return SendJsonError(req, "404 Not Found", "Pet not found");
    }
    pet::BattleFighter me;
    me.name = pet::ToAscii(mine.nickname, 16);
    if (me.name.empty()) {
        me.name = pet::SpeciesLabel(mine.scene_id, mine.species_id);
    }
    me.owner = pet::ToAscii(manager.BoardName(), 14);
    me.scene_id = mine.scene_id;
    me.species_id = mine.species_id;
    me.color = pet::SpeciesColor(mine.scene_id, mine.species_id);
    me.level = mine.level;
    me.hp_max = mine.hp_max;
    me.hp = mine.hp_max;
    pet::BattleFighter foe;
    std::string err;
    if (!ParseFoe(cJSON_GetObjectItem(root, "foe"), &foe, &err)) {
        cJSON_Delete(root);
        return SendJsonError(req, "400 Bad Request", err.c_str());
    }
    cJSON_Delete(root);

    auto result = RunOnMain(req, [&manager](HttpCommandResult& r) {
        r.success = manager.BeginBattleDisplay();
    });
    if (!result) {
        return ESP_OK;
    }
    pet::BattleSession::GetInstance().Start(me, foe);
    cJSON* o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", true);
    cJSON_AddBoolToObject(o, "shown", result->success);
    return SendJsonString(req, PrintJson(o));
}

esp_err_t BattleEventHandler(httpd_req_t* req) {
    std::string body;
    if (!ReadJsonBody(req, body)) {
        return SendJsonError(req, "400 Bad Request", "Invalid or oversized JSON body");
    }
    cJSON* root = cJSON_Parse(body.c_str());
    if (!root) {
        return SendJsonError(req, "400 Bad Request", "Invalid JSON");
    }
    pet::BattleEvent ev;
    ev.actor_me = JsonString(root, "actor") != "foe";
    ev.skill_id = pet::ToAscii(JsonString(root, "skill"), 24);
    ev.effect = pet::ToAscii(JsonString(root, "effect"), 16);
    ev.note = pet::ToAscii(JsonString(root, "note"), 12);
    ev.dmg = std::clamp(JsonInt(root, "dmg"), 0, 99999);
    ev.amount = std::clamp(JsonInt(root, "amount"), 0, 99999);
    ev.hp_me = std::clamp(JsonInt(root, "hp_me"), 0, 99999);
    ev.hp_foe = std::clamp(JsonInt(root, "hp_foe"), 0, 99999);
    ev.sh_me = std::clamp(JsonInt(root, "sh_me"), 0, 99999);
    ev.sh_foe = std::clamp(JsonInt(root, "sh_foe"), 0, 99999);
    ev.rage_me = std::clamp(JsonInt(root, "rage_me"), 0, 100);
    ev.rage_foe = std::clamp(JsonInt(root, "rage_foe"), 0, 100);
    cJSON_Delete(root);
    pet::BattleSession::GetInstance().PushAction(ev);
    cJSON* o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", true);
    return SendJsonString(req, PrintJson(o));
}

esp_err_t BattleEndHandler(httpd_req_t* req) {
    std::string body;
    if (!ReadJsonBody(req, body)) {
        return SendJsonError(req, "400 Bad Request", "Invalid or oversized JSON body");
    }
    cJSON* root = cJSON_Parse(body.c_str());
    if (!root) {
        return SendJsonError(req, "400 Bad Request", "Invalid JSON");
    }
    const bool me_won = JsonString(root, "winner") == "me";
    cJSON_Delete(root);
    pet::BattleSession::GetInstance().End(me_won);
    cJSON* o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "ok", true);
    return SendJsonString(req, PrintJson(o));
}

}  // namespace

ScreensaverManager& ScreensaverManager::GetInstance() {
    static ScreensaverManager inst;
    return inst;
}

void ScreensaverManager::Init() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (initialized_)
            return;
        initialized_ = true;
    }
    LoadFromNvs();
    {
        auto& pets = pet::PetManager::GetInstance();
        pets.Init();
        ScreensaverConfig c = GetConfig();
        pets.SyncRoster("aquarium", c.aq_species);
        pets.SyncRoster("farm", c.farm_species);
        pets.SyncRoster("zoo", c.zoo_species);
        pets.SyncRoster("sky", c.sky_species);
        pets.Flush();
    }
    RegisterMcpTools();
    RegisterPetMcpTools();
#if CONFIG_DIYFOR_SCREENSAVER_SERIAL_CMD
    StartSerialCommandTask();
#endif
    ESP_LOGI(TAG, "ScreensaverManager initialized (enabled=%d, lcd_scene=%s, timeout=%ds)",
             cfg_.enabled, cfg_.lcd_scene.c_str(), cfg_.idle_timeout_sec);
}

void ScreensaverManager::OnNetworkConnected() {
    if (!mdns_started_) {
        mdns_started_ = StartMdns();
    }
    if (!http_server_started_) {
        http_server_started_ = StartHttpServer();
    }
}

void ScreensaverManager::OnDisplayRotationChanged() {
    if (lcd_host_.IsActive() && !lcd_host_.OnDisplayRotationChanged()) {
        ESP_LOGE(TAG, "Failed to resize active screensaver after LCD rotation");
    }
}

bool ScreensaverManager::StartMdns() {
    esp_err_t err = mdns_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "Failed to initialize mDNS: %s", esp_err_to_name(err));
        return false;
    }

    const ScreensaverConfig cfg = GetConfig();
    err = mdns_hostname_set(cfg.mdns_hostname.c_str());
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set mDNS hostname: %s", esp_err_to_name(err));
        return false;
    }

    mdns_instance_name_set(cfg.board_name.c_str());
    mdns_txt_item_t service_txt[] = {{"path", "/screensaver"}, {"board", cfg.board_name.c_str()}};
    err = mdns_service_add("XiaoZhi Screensaver", "_http", "_tcp", kStudioPort, service_txt, 2);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to advertise Screensaver Studio over mDNS: %s", esp_err_to_name(err));
        return false;
    }
    ESP_LOGI(TAG, "Screensaver Studio hostname: http://%s.local:%u", cfg.mdns_hostname.c_str(),
             kStudioPort);
    return true;
}

bool ScreensaverManager::StartHttpServer() {
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = kStudioPort;
    config.max_uri_handlers = 32;
    config.stack_size = 8192;
    config.lru_purge_enable = true;

    httpd_handle_t server = nullptr;
    esp_err_t err = httpd_start(&server, &config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start screensaver Studio HTTP server: %s", esp_err_to_name(err));
        return false;
    }

    const httpd_uri_t routes[] = {
        {.uri = "/api/screensaver/config",
         .method = HTTP_GET,
         .handler = GetConfigHandler,
         .user_ctx = nullptr},
        {.uri = "/api/screensaver/config",
         .method = HTTP_OPTIONS,
         .handler = OptionsHandler,
         .user_ctx = nullptr},
        {.uri = "/api/screensaver/config",
         .method = HTTP_POST,
         .handler = UpdateConfigHandler,
         .user_ctx = nullptr},
        {.uri = "/api/screensaver/action",
         .method = HTTP_OPTIONS,
         .handler = OptionsHandler,
         .user_ctx = nullptr},
        {.uri = "/api/screensaver/action",
         .method = HTTP_POST,
         .handler = ActionHandler,
         .user_ctx = nullptr},
        {.uri = "/api/screensaver/catalog",
         .method = HTTP_GET,
         .handler = GetCatalogHandler,
         .user_ctx = nullptr},
        {.uri = "/api/screensaver/catalog",
         .method = HTTP_OPTIONS,
         .handler = OptionsHandler,
         .user_ctx = nullptr},
        {.uri = "/api/display/rotation",
         .method = HTTP_GET,
         .handler = GetDisplayRotationHandler,
         .user_ctx = nullptr},
        {.uri = "/api/display/rotation",
         .method = HTTP_OPTIONS,
         .handler = OptionsHandler,
         .user_ctx = nullptr},
        {.uri = "/api/display/rotation",
         .method = HTTP_POST,
         .handler = SetDisplayRotationHandler,
         .user_ctx = nullptr},
        {.uri = "/api/device/identity",
         .method = HTTP_GET,
         .handler = GetIdentityHandler,
         .user_ctx = nullptr},
        {.uri = "/api/device/identity",
         .method = HTTP_OPTIONS,
         .handler = OptionsHandler,
         .user_ctx = nullptr},
        {.uri = "/api/pets",
         .method = HTTP_GET,
         .handler = GetPetsHandler,
         .user_ctx = nullptr},
        {.uri = "/api/pets",
         .method = HTTP_OPTIONS,
         .handler = OptionsHandler,
         .user_ctx = nullptr},
        {.uri = "/api/pets/train",
         .method = HTTP_POST,
         .handler = TrainPetHandler,
         .user_ctx = nullptr},
        {.uri = "/api/pets/train",
         .method = HTTP_OPTIONS,
         .handler = OptionsHandler,
         .user_ctx = nullptr},
        {.uri = "/api/pets/export",
         .method = HTTP_GET,
         .handler = ExportPetHandler,
         .user_ctx = nullptr},
        {.uri = "/api/pets/export",
         .method = HTTP_OPTIONS,
         .handler = OptionsHandler,
         .user_ctx = nullptr},
        {.uri = "/api/pets/select",
         .method = HTTP_POST,
         .handler = SelectPetHandler,
         .user_ctx = nullptr},
        {.uri = "/api/pets/select",
         .method = HTTP_OPTIONS,
         .handler = OptionsHandler,
         .user_ctx = nullptr},
        {.uri = "/api/pets/match_result",
         .method = HTTP_POST,
         .handler = MatchResultHandler,
         .user_ctx = nullptr},
        {.uri = "/api/pets/match_result",
         .method = HTTP_OPTIONS,
         .handler = OptionsHandler,
         .user_ctx = nullptr},
        {.uri = "/api/battle/start",
         .method = HTTP_POST,
         .handler = BattleStartHandler,
         .user_ctx = nullptr},
        {.uri = "/api/battle/start",
         .method = HTTP_OPTIONS,
         .handler = OptionsHandler,
         .user_ctx = nullptr},
        {.uri = "/api/battle/event",
         .method = HTTP_POST,
         .handler = BattleEventHandler,
         .user_ctx = nullptr},
        {.uri = "/api/battle/event",
         .method = HTTP_OPTIONS,
         .handler = OptionsHandler,
         .user_ctx = nullptr},
        {.uri = "/api/battle/end",
         .method = HTTP_POST,
         .handler = BattleEndHandler,
         .user_ctx = nullptr},
        {.uri = "/api/battle/end",
         .method = HTTP_OPTIONS,
         .handler = OptionsHandler,
         .user_ctx = nullptr},
    };
    for (const auto& route : routes) {
        err = httpd_register_uri_handler(server, &route);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to register screensaver Studio route %s: %s", route.uri,
                     esp_err_to_name(err));
            httpd_stop(server);
            return false;
        }
    }

    ESP_LOGI(TAG, "Screensaver API available on port %u", kStudioPort);
    return true;
}

void ScreensaverManager::LoadFromNvs() {
    Settings settings(kNvsNamespace, false);
    std::string raw = settings.GetString(kNvsCfgKey, "");
    ScreensaverConfig loaded;
    if (!raw.empty()) {
        ApplyJsonToConfig(raw, loaded, nullptr);
    }
    loaded.Clamp();
    std::lock_guard<std::mutex> lk(mu_);
    cfg_ = loaded;
}

void ScreensaverManager::SaveToNvs(const ScreensaverConfig& cfg) {
    Settings settings(kNvsNamespace, true);
    settings.SetString(kNvsCfgKey, ConfigToJson(cfg));
}

bool ScreensaverManager::IsLcdBranchActive() const {
    auto* display = Board::GetInstance().GetDisplay();
    return display && display->SupportsGuiOperations() && !display->IsMonochrome();
}

bool ScreensaverManager::IsOledBranchActive() const {
    auto* display = Board::GetInstance().GetDisplay();
    return display && display->SupportsGuiOperations() && display->IsMonochrome();
}

std::vector<ScreensaverInfo> ScreensaverManager::ListAvailableScenes() const {
    std::vector<ScreensaverInfo> list;
    if (IsLcdBranchActive()) {
        auto lcd_list = lcd_host_.ListScenes();
        list.insert(list.end(), lcd_list.begin(), lcd_list.end());
    } else if (IsOledBranchActive()) {
        auto oled_list = oled_host_.ListScenes();
        list.insert(list.end(), oled_list.begin(), oled_list.end());
    }
    return list;
}

ScreensaverConfig ScreensaverManager::GetConfig() const {
    std::lock_guard<std::mutex> lk(mu_);
    return cfg_;
}

void ScreensaverManager::OnDeviceStateChanged(DeviceState new_state) {
    current_state_ = new_state;
    idle_seconds_ = 0;
    dismissed_until_next_idle_ = false;

    if (new_state != kDeviceStateIdle) {
        HideNow();
        return;
    }

    ScreensaverConfig cfg = GetConfig();
    if (cfg.enabled && cfg.idle_timeout_sec == 0) {
        ShowNow();
    }
}

void ScreensaverManager::OnClockTick() {
    pet::PetManager::GetInstance().Tick();
    if (current_state_ != kDeviceStateIdle) {
        return;
    }
    if (lcd_host_.IsActive() || oled_host_.IsActive() || dismissed_until_next_idle_) {
        return;
    }

    ScreensaverConfig cfg = GetConfig();
    if (!cfg.enabled)
        return;

    ++idle_seconds_;
    if (idle_seconds_ >= cfg.idle_timeout_sec) {
        ShowNow();
    }
}

bool ScreensaverManager::ShowNow() {
    ScreensaverConfig cfg = GetConfig();
    if (!cfg.enabled) {
        return false;
    }

    if (IsLcdBranchActive()) {
        if (cfg.lcd_scene == "none" || !lcd_host_.HasScene(cfg.lcd_scene)) {
            return false;
        }
        dismissed_until_next_idle_ = false;
        return lcd_host_.Start(
            cfg.lcd_scene, cfg,
            [this]() {
                dismissed_until_next_idle_ = true;
                lcd_host_.Stop();
            },
            [this](const std::string& scene_id, const std::vector<std::string>& roster) {
                SyncRosterFromScene(scene_id, roster);
            });
    }

    if (IsOledBranchActive()) {
        if (cfg.oled_scene == "none" || !oled_host_.HasScene(cfg.oled_scene)) {
            return false;
        }
        return oled_host_.Start(cfg.oled_scene, cfg);
    }

    return false;
}

void ScreensaverManager::HideNow() {
    pet::PetManager::GetInstance().Flush();
    if (lcd_host_.IsActive()) {
        lcd_host_.Stop();
    }
    if (oled_host_.IsActive()) {
        oled_host_.Stop();
    }
}

bool ScreensaverManager::SetScene(const std::string& scene_id, bool show_now) {
    if (scene_id != "none" && !lcd_host_.HasScene(scene_id) && !oled_host_.HasScene(scene_id)) {
        return false;
    }

    ScreensaverConfig copy;
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (IsOledBranchActive()) {
            cfg_.oled_scene = scene_id;
        } else {
            cfg_.lcd_scene = scene_id;
        }
        if (scene_id != "none") {
            cfg_.enabled = true;
        }
        cfg_.Clamp();
        copy = cfg_;
    }
    SaveToNvs(copy);
    dismissed_until_next_idle_ = false;

    if (scene_id == "none") {
        HideNow();
        return true;
    }

    if (show_now && current_state_ == kDeviceStateIdle) {
        return ShowNow();
    }
    if (lcd_host_.IsActive() && IsLcdBranchActive()) {
        return ShowNow();
    }
    return true;
}

bool ScreensaverManager::UpdateConfigJson(const std::string& json_str, std::string* error) {
    ScreensaverConfig updated;
    std::string prev_lcd_scene;
    std::string prev_host;
    std::string prev_board_name;
    {
        std::lock_guard<std::mutex> lk(mu_);
        updated = cfg_;
        prev_lcd_scene = cfg_.lcd_scene;
        prev_host = cfg_.mdns_hostname;
        prev_board_name = cfg_.board_name;
    }

    if (!ApplyJsonToConfig(json_str, updated, error)) {
        return false;
    }

    {
        std::lock_guard<std::mutex> lk(mu_);
        cfg_ = updated;
    }
    SaveToNvs(updated);

    if (mdns_started_ && updated.mdns_hostname != prev_host) {
        if (mdns_hostname_set(updated.mdns_hostname.c_str()) == ESP_OK) {
            ESP_LOGI(TAG, "mDNS hostname changed to %s.local", updated.mdns_hostname.c_str());
        }
    }
    if (mdns_started_ && updated.board_name != prev_board_name) {
        mdns_instance_name_set(updated.board_name.c_str());
    }

    if (!updated.enabled || updated.lcd_scene == "none") {
        HideNow();
        return true;
    }

    if (lcd_host_.IsActive()) {
        if (updated.lcd_scene != prev_lcd_scene) {
            ShowNow();
        } else {
            lcd_host_.ApplyConfig(updated);
        }
    } else if (current_state_ == kDeviceStateIdle && !dismissed_until_next_idle_ &&
               idle_seconds_ >= updated.idle_timeout_sec) {
        ShowNow();
    }
    return true;
}

bool ScreensaverManager::Interact(const std::string& action, int norm_x, int norm_y,
                                  const std::string& species_id) {
    if (!IsLcdBranchActive()) {
        return false;
    }
    if (!lcd_host_.IsActive()) {
        if (current_state_ != kDeviceStateIdle || !ShowNow()) {
            return false;
        }
    }

    if (action == "feed") {
        lcd_host_.TriggerInteract(InteractionAction::kFeed, norm_x, norm_y);
        return true;
    }
    if (action == "tease" || action == "poke") {
        lcd_host_.TriggerInteract(InteractionAction::kTease, norm_x, norm_y);
        return true;
    }
    if (action == "add" || action == "add_fish") {
        lcd_host_.TriggerInteract(InteractionAction::kAddEntity, norm_x, norm_y, species_id);
        return true;
    }
    if (action == "remove") {
        lcd_host_.TriggerInteract(InteractionAction::kRemoveEntity, norm_x, norm_y);
        return true;
    }
    return false;
}

void ScreensaverManager::SyncRosterFromScene(const std::string& scene_id,
                                             const std::vector<std::string>& roster) {
    if (roster.empty())
        return;
    pet::PetManager::GetInstance().SyncRoster(scene_id, roster);
    ScreensaverConfig copy;
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (scene_id == "aquarium") {
            cfg_.aq_species = roster;
        } else if (scene_id == "farm") {
            cfg_.farm_species = roster;
        } else if (scene_id == "zoo") {
            cfg_.zoo_species = roster;
        } else if (scene_id == "sky") {
            cfg_.sky_species = roster;
        } else {
            return;
        }
        cfg_.Clamp();
        copy = cfg_;
    }
    SaveToNvs(copy);
}

void ScreensaverManager::RegisterMcpTools() {
    auto& mcp = McpServer::GetInstance();

    mcp.AddTool(
        "self.screensaver.list",
        "List available standby screensavers for the active display (LCD or OLED) and return the "
        "current configuration.",
        PropertyList(), [this](const PropertyList&) -> ReturnValue {
            cJSON* root = cJSON_CreateObject();
            cJSON_AddStringToObject(root, "branch", IsOledBranchActive() ? "oled" : "lcd");
            cJSON* scenes = cJSON_AddArrayToObject(root, "scenes");
            for (const auto& info : ListAvailableScenes()) {
                cJSON* item = cJSON_CreateObject();
                cJSON_AddStringToObject(item, "id", info.id);
                cJSON_AddStringToObject(item, "name", info.display_name);
                cJSON_AddStringToObject(item, "description", info.description);
                cJSON* sp_arr = cJSON_AddArrayToObject(item, "species");
                for (const auto& sp : GetSceneSpeciesCatalog(info.id)) {
                    cJSON* sp_obj = cJSON_CreateObject();
                    cJSON_AddStringToObject(sp_obj, "id", sp.id);
                    cJSON_AddStringToObject(sp_obj, "name", sp.display_name);
                    cJSON_AddItemToArray(sp_arr, sp_obj);
                }
                cJSON_AddItemToArray(scenes, item);
            }
            cJSON* none_item = cJSON_CreateObject();
            cJSON_AddStringToObject(none_item, "id", "none");
            cJSON_AddStringToObject(none_item, "name", "Off");
            cJSON_AddStringToObject(none_item, "description", "Disable screensaver");
            cJSON_AddItemToArray(scenes, none_item);

            cJSON* cfg_json = cJSON_Parse(ConfigToJson(GetConfig()).c_str());
            if (cfg_json) {
                cJSON_AddItemToObject(root, "config", cfg_json);
            }
            return root;
        });

    mcp.AddTool("self.screensaver.set_scene",
                "Select standby screensaver scene: 'aquarium' (fish tank), 'farm' (poultry), 'zoo' "
                "(safari animals), 'sky' (flying birds), or 'none'. Saved to NVS.",
                PropertyList({Property("scene", kPropertyTypeString)}),
                [this](const PropertyList& props) -> ReturnValue {
                    std::string scene = props["scene"].value<std::string>();
                    if (!SetScene(scene, true)) {
                        return std::string("Unsupported screensaver scene: ") + scene;
                    }
                    return true;
                });

    mcp.AddTool(
        "self.screensaver.set_config",
        "Update screensaver parameters using a JSON object string (e.g. aq_wallpaper, aq_species, "
        "farm_wallpaper, farm_species, zoo_wallpaper, zoo_species, sky_wallpaper, sky_species, "
        "idle_timeout_sec, show_clock, show_hud).",
        PropertyList({Property("config_json", kPropertyTypeString)}),
        [this](const PropertyList& props) -> ReturnValue {
            std::string err;
            if (!UpdateConfigJson(props["config_json"].value<std::string>(), &err)) {
                return err.empty() ? std::string("Invalid config JSON") : err;
            }
            return ConfigToJson(GetConfig());
        });

    mcp.AddTool(
        "self.screensaver.interact",
        "Interact with the active LCD screensaver: action = 'feed', 'tease', 'add', or 'remove'. "
        "Optional species (e.g. 'shark', 'puffer', 'rooster', 'lion', 'panda', 'eagle') and "
        "x,y (0..100%).",
        PropertyList({Property("action", kPropertyTypeString),
                      Property("species", kPropertyTypeString, ""),
                      Property("x", kPropertyTypeInteger, 50, 0, 100),
                      Property("y", kPropertyTypeInteger, 50, 0, 100)}),
        [this](const PropertyList& props) -> ReturnValue {
            std::string action = props["action"].value<std::string>();
            std::string species = props["species"].value<std::string>();
            int x = props["x"].value<int>();
            int y = props["y"].value<int>();
            return Interact(action, x, y, species);
        });

    mcp.AddTool("self.screensaver.show", "Show the configured screensaver now (when idle).",
                PropertyList(), [this](const PropertyList&) -> ReturnValue { return ShowNow(); });

    mcp.AddTool("self.screensaver.hide", "Hide the active screensaver and return to assistant UI.",
                PropertyList(), [this](const PropertyList&) -> ReturnValue {
                    dismissed_until_next_idle_ = true;
                    HideNow();
                    return true;
                });
}

std::string ScreensaverManager::BoardId() const {
    std::string mac = SystemInfo::GetMacAddress();
    std::string id;
    for (char c : mac) {
        if (c != ':') {
            id.push_back(static_cast<char>(toupper(static_cast<unsigned char>(c))));
        }
    }
    return id;
}

std::string ScreensaverManager::BoardName() const {
    std::lock_guard<std::mutex> lk(mu_);
    return cfg_.board_name;
}

std::string ScreensaverManager::MdnsHost() const {
    std::lock_guard<std::mutex> lk(mu_);
    return cfg_.mdns_hostname + ".local";
}

void ScreensaverManager::EnsureScreensaverVisibleForFx() {
    // Best effort: effects only play on the LCD screensaver, and only while the device is idle.
    if (!lcd_host_.IsActive() && IsLcdBranchActive() && current_state_ == kDeviceStateIdle) {
        ShowNow();
    }
}

bool ScreensaverManager::OpenPetScreen() {
    EnsureScreensaverVisibleForFx();
    return lcd_host_.OpenPetScreen();
}

bool ScreensaverManager::BeginBattleDisplay() {
    EnsureScreensaverVisibleForFx();
    return lcd_host_.IsActive();
}

pet::TrainResult ScreensaverManager::TrainPet(const std::string& target, const std::string& drill) {
    EnsureScreensaverVisibleForFx();
    return pet::PetManager::GetInstance().Train(target, drill);
}

pet::MatchOutcome ScreensaverManager::ApplyPetMatch(const std::string& uid,
                                                    const std::string& winner_uid, int xp_gained,
                                                    const std::string& sig,
                                                    const std::string& opponent_name) {
    EnsureScreensaverVisibleForFx();
    return pet::PetManager::GetInstance().ApplyMatchResult(BoardId(), uid, winner_uid, xp_gained,
                                                           sig, opponent_name);
}

void ScreensaverManager::RegisterPetMcpTools() {
    auto& mcp = McpServer::GetInstance();

    mcp.AddTool(
        "self.pet.get_status",
        "Get a pet's name, species, level, XP, stats (HP/ATK/DEF/SPD), energy, mood, win/loss "
        "record and unlocked skills. 'target' is a pet uid, nickname or species id (e.g. 'lion'); "
        "empty = the champion. With target 'all' list every pet.",
        PropertyList({Property("target", kPropertyTypeString, "")}),
        [](const PropertyList& props) -> ReturnValue {
            auto& pets = pet::PetManager::GetInstance();
            std::string target = props["target"].value<std::string>();
            if (target == "all") {
                return pets.ListJson();
            }
            pet::PetProfile p;
            if (!pets.GetPet(target, &p)) {
                return std::string("{\"error\":\"Pet not found\"}");
            }
            return pets.PetJson(p);
        });

    mcp.AddTool(
        "self.pet.select_champion",
        "Choose which pet is the active champion for arena battles. 'target' is a pet uid, "
        "nickname or species id such as 'shark', 'rooster', 'lion' or 'eagle'.",
        PropertyList({Property("target", kPropertyTypeString)}),
        [](const PropertyList& props) -> ReturnValue {
            pet::PetProfile p;
            std::string err;
            if (!pet::PetManager::GetInstance().SelectChampion(props["target"].value<std::string>(),
                                                               &p, &err)) {
                return std::string("{\"error\":\"") + err + "\"}";
            }
            return pet::PetManager::GetInstance().PetJson(p);
        });

    mcp.AddTool(
        "self.pet.train",
        "Train a pet. drill = 'atk' (attack), 'def' (defense), 'spd' (speed) or 'rest' (recover "
        "energy). Training costs 20 energy and gives 20-35 XP plus a stat boost; it can level the "
        "pet up and unlock skills. 'target' is a pet uid, nickname or species id; empty = champion.",
        PropertyList({Property("target", kPropertyTypeString, ""),
                      Property("drill", kPropertyTypeString, "atk")}),
        [this](const PropertyList& props) -> ReturnValue {
            pet::TrainResult r =
                TrainPet(props["target"].value<std::string>(), props["drill"].value<std::string>());
            if (!r.ok) {
                return std::string("{\"error\":\"") + r.error + "\"}";
            }
            return TrainResultJson(r);
        });

    mcp.AddTool(
        "self.pet.open_screen",
        "Open the pet training screen on the LCD (pick a pet, see level / stats / skills, train it "
        "with touch buttons).",
        PropertyList(), [this](const PropertyList&) -> ReturnValue {
            return OpenPetScreen() ? std::string("{\"ok\":true}")
                                   : std::string("{\"error\":\"LCD screensaver not available\"}");
        });

    mcp.AddTool(
        "self.pet.export_fighter",
        "Export a signed fighter JSON package for the web arena (arena_battle.html). 'target' is "
        "a pet uid, nickname or species id; empty = champion.",
        PropertyList({Property("target", kPropertyTypeString, "")}),
        [this](const PropertyList& props) -> ReturnValue {
            std::string json;
            std::string err;
            if (!pet::PetManager::GetInstance().ExportJson(BoardId(), BoardName(),
                                                           props["target"].value<std::string>(),
                                                           &json, &err)) {
                return std::string("{\"error\":\"") + err + "\"}";
            }
            return json;
        });
}

void ScreensaverManager::ProcessSerialLine(const std::string& line) {
    if (line.rfind("@SS:", 0) != 0)
        return;

    std::string cmd = line.substr(4);
    while (!cmd.empty() && (cmd.back() == '\r' || cmd.back() == '\n' || cmd.back() == ' ')) {
        cmd.pop_back();
    }

    if (cmd == "GET") {
        std::printf("@SS:CFG %s\n", ConfigToJson(GetConfig()).c_str());
        std::fflush(stdout);
        return;
    }

    if (cmd == "LIST") {
        cJSON* arr = cJSON_CreateArray();
        for (const auto& info : ListAvailableScenes()) {
            cJSON* obj = cJSON_CreateObject();
            cJSON_AddStringToObject(obj, "id", info.id);
            cJSON_AddStringToObject(obj, "name", info.display_name);
            cJSON_AddStringToObject(obj, "branch",
                                    info.branch == ScreensaverBranch::kLcd ? "lcd" : "oled");
            cJSON_AddItemToArray(arr, obj);
        }
        char* s = cJSON_PrintUnformatted(arr);
        std::printf("@SS:LIST %s\n", s ? s : "[]");
        std::fflush(stdout);
        if (s)
            cJSON_free(s);
        cJSON_Delete(arr);
        return;
    }

    if (cmd.rfind("SET ", 0) == 0) {
        std::string payload = cmd.substr(4);
        Application::GetInstance().Schedule([this, payload]() {
            std::string err;
            if (UpdateConfigJson(payload, &err)) {
                std::printf("@SS:OK %s\n", ConfigToJson(GetConfig()).c_str());
            } else {
                std::printf("@SS:ERR %s\n", err.c_str());
            }
            std::fflush(stdout);
        });
        return;
    }

    if (cmd.rfind("ACT ", 0) == 0) {
        std::string payload = cmd.substr(4);
        Application::GetInstance().Schedule([this, payload]() {
            cJSON* root = cJSON_Parse(payload.c_str());
            if (!root) {
                std::printf("@SS:ERR bad json\n");
                std::fflush(stdout);
                return;
            }
            cJSON* act_v = cJSON_GetObjectItem(root, "action");
            std::string act =
                (cJSON_IsString(act_v) && act_v->valuestring) ? act_v->valuestring : "";
            cJSON* sp_v = cJSON_GetObjectItem(root, "species");
            std::string sp = (cJSON_IsString(sp_v) && sp_v->valuestring) ? sp_v->valuestring : "";
            int x = 50;
            int y = 50;
            cJSON* xv = cJSON_GetObjectItem(root, "x");
            cJSON* yv = cJSON_GetObjectItem(root, "y");
            if (cJSON_IsNumber(xv))
                x = xv->valueint;
            if (cJSON_IsNumber(yv))
                y = yv->valueint;
            cJSON_Delete(root);

            bool ok = false;
            if (act == "show") {
                ok = ShowNow();
            } else if (act == "hide") {
                dismissed_until_next_idle_ = true;
                HideNow();
                ok = true;
            } else {
                ok = Interact(act, x, y, sp);
            }
            std::printf(ok ? "@SS:OK\n" : "@SS:ERR cannot_interact\n");
            std::fflush(stdout);
        });
    }
}

void ScreensaverManager::StartSerialCommandTask() {
    xTaskCreate(
        [](void* arg) {
            auto* self = static_cast<ScreensaverManager*>(arg);
            int flags = fcntl(STDIN_FILENO, F_GETFL, 0);
            if (flags >= 0) {
                fcntl(STDIN_FILENO, F_SETFL, flags | O_NONBLOCK);
            }

#if CONFIG_IDF_TARGET_ESP32S3 && CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG_ENABLED
            bool usj_ready = usb_serial_jtag_is_driver_installed();
            if (!usj_ready) {
                usb_serial_jtag_driver_config_t usj_cfg = {
                    .tx_buffer_size = 512,
                    .rx_buffer_size = 512,
                };
                usj_ready = (usb_serial_jtag_driver_install(&usj_cfg) == ESP_OK);
            }
            std::string usj_buf;
#endif
            std::string stdin_buf;
            char ch_buf[64];

            auto feed_chars = [&](std::string& acc, const char* data, int len) {
                for (int i = 0; i < len; ++i) {
                    char c = data[i];
                    if (c == '\n') {
                        if (!acc.empty()) {
                            self->ProcessSerialLine(acc);
                            acc.clear();
                        }
                    } else if (c != '\r') {
                        if (acc.size() < 768) {
                            acc.push_back(c);
                        } else {
                            acc.clear();
                        }
                    }
                }
            };

            while (true) {
                ssize_t n = read(STDIN_FILENO, ch_buf, sizeof(ch_buf));
                if (n > 0) {
                    feed_chars(stdin_buf, ch_buf, static_cast<int>(n));
                }
#if CONFIG_IDF_TARGET_ESP32S3 && CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG_ENABLED
                if (usj_ready) {
                    int un = usb_serial_jtag_read_bytes(ch_buf, sizeof(ch_buf), 0);
                    if (un > 0) {
                        feed_chars(usj_buf, ch_buf, un);
                    }
                }
#endif
                vTaskDelay(pdMS_TO_TICKS(60));
            }
        },
        "ss_serial", 4096, this, 1, nullptr);
}

}  // namespace diyfor::screensaver
