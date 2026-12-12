#pragma once
// ============================================================================
// Модуль авторизации и RBAC.
//
// Эндпоинты:
//   1. POST   /api/v1.1/auth/register
//   2. POST   /api/v1.1/auth/login            (+ rate-limiting, журнал неудач)
//   3. GET    /api/v1.1/auth/profile
//   4. POST   /api/v1.1/auth/refresh
//   5. GET    /api/v1.1/auth/users            (admin/owner)
//   6. PUT    /api/v1.1/auth/users/password
//   7. DELETE /api/v1.1/auth/users            (admin/owner)
//   8. POST   /api/v1.1/auth/logout
//   9. GET    /api/v1.1/auth/my-sessions      (добавлен, контрольный вопрос 8)
//
// Метки в комментариях:
//   [FIX]   — исправление несоответствия ТЗ, выявленного при тестировании;
//   [CQn]   — доработка по контрольному вопросу n (практический блок).
// ============================================================================

#include <string>
#include <sstream>
#include <iomanip>
#include <ctime>
#include <map>
#include <mutex>
#include "../lib/httplib.h"
#include "../database.hpp"
#include "../json.hpp"
#include "../crypto.hpp"

namespace Auth {
    using namespace std;
    using Server   = httplib::Server;
    using Request  = httplib::Request;
    using Response = httplib::Response;

    // [CQ22] jget() перенесена в json.hpp; делаем её видимой в namespace Auth,
    // чтобы старые вызовы Auth::jget(...) продолжили компилироваться.
    using ::jget;

    // [CQ4] Текст отказа по политике ИБ (403).
    inline const char* FORBIDDEN_MSG =
        "Вам недоступен текущий раздел в соответствии с политикой ИБ";

    // Токен из заголовка "Authorization: Bearer <token>" (или "").
    inline string bearer(const Request& req) {
        string h = req.get_header_value("Authorization");
        return h.rfind("Bearer ", 0) == 0 ? h.substr(7) : "";
    }

    // Проверка токена (аутентификация). Возвращает id или 0. Заполняет role и name.
    inline int auth(const Request& req, string& role, string& name) {
        string t = bearer(req);
        if (t.empty()) return 0;

        auto r = db_row(
            "SELECT u.id,u.role,u.username,s.expires_at "
            "FROM sessions s JOIN users u ON s.user_id=u.id "
            "WHERE s.token=?;",
            {t});

        if (r.size() < 4) return 0;
        if (r[3] <= now_iso()) return 0;   // просрочено

        role = r[1];
        name = r[2];
        return stoi(r[0]);
    }

    inline bool admin(const string& r) {
        return r == "admin" || r == "owner";
    }

    // Единые ответы об ошибках доступа.
    inline void deny401(Response& res) {
        JObj o; o.str("error", "Unauthorized: token is missing, invalid or expired");
        res.status = 401;
        res.set_content(o.str(), "application/json");
    }
    inline void deny403(Response& res) {
        JObj o; o.str("error", FORBIDDEN_MSG);
        res.status = 403;
        res.set_content(o.str(), "application/json");
    }

    // [FIX] Требовать роль admin/owner. Раньше без токена отвечали 403,
    // по ТЗ нужно 401 (нет токена) и 403 (нет прав).
    inline int require_admin(const Request& req, Response& res, string& role, string& name) {
        int uid = auth(req, role, name);
        if (!uid)          { deny401(res); return 0; }
        if (!admin(role))  { deny403(res); return 0; }
        return uid;
    }

    // [FIX][CQ12] Может ли actor управлять учётной записью target (пароль/удаление).
    // ТЗ п. 3.4: admin — себе и группе user; owner — всем.
    inline bool can_manage(const string& actor_role, const string& actor_name,
                           const string& target_role, const string& target_name) {
        if (actor_name == target_name) return true;   // себе — всегда
        if (actor_role == "owner") return true;
        if (actor_role == "admin") return target_role == "user";
        return false;
    }

    // ---- [CQ19] Rate-limiting входа -----------------------------------------
    struct LoginGuard {
        int    fails = 0;
        time_t blocked_until = 0;
    };
    inline map<string, LoginGuard> login_guard;   // ключ: IP|username
    inline mutex login_guard_lock;

    // Сколько секунд осталось до разблокировки (0 — не заблокирован).
    inline long long login_blocked_for(const string& key) {
        lock_guard<mutex> g(login_guard_lock);
        auto it = login_guard.find(key);
        if (it == login_guard.end()) return 0;
        time_t now = time(nullptr);
        if (it->second.blocked_until > now) return (long long)(it->second.blocked_until - now);
        if (it->second.blocked_until != 0) login_guard.erase(it);   // блокировка истекла
        return 0;
    }
    inline void login_failed(const string& key) {
        lock_guard<mutex> g(login_guard_lock);
        auto& s = login_guard[key];
        if (++s.fails >= LOGIN_MAX_ATTEMPTS) {
            s.blocked_until = time(nullptr) + LOGIN_BLOCK_SECONDS;
            s.fails = 0;
        }
    }
    inline void login_succeeded(const string& key) {
        lock_guard<mutex> g(login_guard_lock);
        login_guard.erase(key);
    }

    inline void init_routes(Server& svr) {

        // ─── 1. Регистрация ─────────────────────────────────────────────────
        svr.Post("/api/v1.1/auth/register", [](const Request& req, Response& res) {
            string u  = jget(req.body, "username");
            string p  = jget(req.body, "password");
            string em = jget(req.body, "email");       // [CQ16] необязательно
            string fn = jget(req.body, "full_name");   // [CQ16] необязательно

            JObj o;
            if (u.empty() || p.size() < 4) {
                res.status = 400;
                o.str("error", "Invalid input: username required, password >= 4 chars");
            } else if (!em.empty() && (em.find('@') == string::npos || em.size() > 254)) {
                res.status = 400;
                o.str("error", "Invalid email");
            } else if (db_run("INSERT INTO users (username,password,email,full_name,created_at) "
                              "VALUES (?,?,?,?,?);",
                              {u, hash_password(p), em, fn, now_iso()})) {
                write_log("SUCCESS", "Registered: " + u);
                res.status = 201;
                o.str("message", "User registered");
            } else {
                res.status = 409;
                o.str("error", "Username already exists");
            }
            res.set_content(o.str(), "application/json");
        });

        // ─── 2. Логин ───────────────────────────────────────────────────────
        svr.Post("/api/v1.1/auth/login", [](const Request& req, Response& res) {
            string u = jget(req.body, "username");
            string p = jget(req.body, "password");
            string key = req.remote_addr + "|" + u;

            JObj o;
            // [CQ19] 5 неудачных попыток -> блокировка на 60 секунд (429)
            if (long long left = login_blocked_for(key)) {
                write_log("BLOCKED", "Login blocked: " + u + " from " + req.remote_addr);
                res.status = 429;
                res.set_header("Retry-After", to_string(left));
                o.str("error", "Too many failed attempts, try again later");
                o.int_("retry_after_seconds", left);
                res.set_content(o.str(), "application/json");
                return;
            }

            auto r = db_row("SELECT id,role,password FROM users WHERE username=?;", {u});

            if (r.size() < 3 || !verify_password(p, r[2])) {
                login_failed(key);
                // [CQ14] неуспешный вход фиксируется в журнале
                write_log("FAILED", "Login failed: " + u + " from " + req.remote_addr);
                res.status = 401;
                o.str("error", "Invalid credentials");
            } else {
                login_succeeded(key);
                string token = make_token();
                string expires = future_iso(TOKEN_TTL_SECONDS);
                db_run("INSERT INTO sessions (token,user_id,expires_at,created_at) VALUES (?,?,?,?);",
                       {token, r[0], expires, now_iso()});
                write_log("SUCCESS", "Login: " + u);
                o.str("token", token);
                o.str("role", r[1]);
            }
            res.set_content(o.str(), "application/json");
        });

        // ─── 3. Профиль ─────────────────────────────────────────────────────
        svr.Get("/api/v1.1/auth/profile", [](const Request& req, Response& res) {
            string role, name;
            if (!auth(req, role, name)) { deny401(res); return; }

            auto r = db_row("SELECT expires_at FROM sessions WHERE token=?;", {bearer(req)});

            // Считаем TTL в C++.
            long long ttl = 0;
            if (!r.empty() && !r[0].empty()) {
                std::tm tm_buf{};
                std::istringstream ss(r[0]);
                ss >> std::get_time(&tm_buf, "%Y-%m-%d %H:%M:%S");
                if (!ss.fail()) {
                    tm_buf.tm_isdst = -1;
                    std::time_t exp = std::mktime(&tm_buf);
                    std::time_t now = std::time(nullptr);
                    ttl = (long long)(exp - now);
                    if (ttl < 0) ttl = 0;
                }
            }

            auto u = db_row("SELECT email,full_name,created_at FROM users WHERE username=?;", {name});

            JObj o;
            o.str("username", name);
            o.str("role", role);
            if (u.size() == 3) {
                o.str("email", u[0]);
                o.str("full_name", u[1]);
                o.str("created_at", u[2]);
            }
            o.int_("ttl_seconds_left", ttl);
            res.set_content(o.str(), "application/json");
        });

        // ─── 4. Refresh ─────────────────────────────────────────────────────
        svr.Post("/api/v1.1/auth/refresh", [](const Request& req, Response& res) {
            string role, name;
            if (!auth(req, role, name)) { deny401(res); return; }

            db_run("UPDATE sessions SET expires_at=? WHERE token=?;",
                   {future_iso(TOKEN_TTL_SECONDS), bearer(req)});

            JObj o;
            o.str("message", "Token refreshed");
            res.set_content(o.str(), "application/json");
        });

        // ─── 5. Список пользователей (admin/owner) ──────────────────────────
        svr.Get("/api/v1.1/auth/users", [](const Request& req, Response& res) {
            string role, name;
            if (!require_admin(req, res, role, name)) return;   // [FIX][CQ4]

            JArr arr;
            for (auto& r : db_all("SELECT id,username,role,email,full_name,created_at FROM users;")) {
                JObj o;
                o.int_("id", stoll(r[0]));
                o.str("username", r[1]);
                o.str("role", r[2]);
                o.str("email", r[3]);
                o.str("full_name", r[4]);
                o.str("created_at", r[5]);
                arr.add(o.str());
            }
            res.set_content(arr.str(), "application/json");
        });

        // ─── 6. Смена пароля ────────────────────────────────────────────────
        svr.Put("/api/v1.1/auth/users/password", [](const Request& req, Response& res) {
            string role, name;
            if (!auth(req, role, name)) { deny401(res); return; }

            string target = jget(req.body, "username");
            if (target.empty()) target = name;
            string np = jget(req.body, "new_password");

            auto t = db_row("SELECT id,role FROM users WHERE username=?;", {target});

            JObj o;
            if (t.empty()) {                                          // [FIX] было 200
                res.status = 404; o.str("error", "User not found");
            } else if (!can_manage(role, name, t[1], target)) {      // [FIX][CQ12]
                deny403(res); return;
            } else if (np.size() < 4) {
                res.status = 400; o.str("error", "Password too short");
            } else if (db_run("UPDATE users SET password=? WHERE id=?;",
                              {hash_password(np), t[0]})) {
                // [CQ11] Все старые сессии пользователя завершаются.
                db_run("DELETE FROM sessions WHERE user_id=?;", {t[0]});
                write_log("SUCCESS", "Password changed: " + target + " by " + name);
                o.str("status", "Password updated, all sessions of the user are closed");
            } else {
                res.status = 500; o.str("error", "DB error");
            }
            res.set_content(o.str(), "application/json");
        });

        // ─── 7. Удаление пользователя (admin/owner) ─────────────────────────
        svr.Delete("/api/v1.1/auth/users", [](const Request& req, Response& res) {
            string role, name;
            if (!require_admin(req, res, role, name)) return;   // [FIX]

            string target = jget(req.body, "username");
            auto t = db_row("SELECT id,role FROM users WHERE username=?;", {target});

            JObj o;
            if (target.empty() || target == "owner1") {
                res.status = 400;
                o.str("error", "Invalid target");
            } else if (t.empty()) {
                res.status = 404;
                o.str("error", "User not found");
            } else if (!can_manage(role, name, t[1], target)) {      // [FIX] admin — только user
                deny403(res); return;
            } else {
                // [CQ17] Каскадное удаление: расчёты и сессии пользователя.
                // В новой БД это делает ON DELETE CASCADE; явные DELETE оставлены
                // для баз, созданных старой версией схемы без внешних ключей.
                db_run("DELETE FROM works WHERE user_id=?;",    {t[0]});
                db_run("DELETE FROM sessions WHERE user_id=?;", {t[0]});
                if (db_run("DELETE FROM users WHERE id=?;", {t[0]})) {
                    write_log("SUCCESS", "User deleted: " + target + " by " + name);
                    o.str("status", "User deleted");
                } else {
                    res.status = 500;
                    o.str("error", "DB error");
                }
            }
            res.set_content(o.str(), "application/json");
        });

        // ─── 8. Logout ──────────────────────────────────────────────────────
        // [CQ7] Удаляет текущую сессию — токен перестаёт действовать сразу.
        svr.Post("/api/v1.1/auth/logout", [](const Request& req, Response& res) {
            string role, name;
            if (!auth(req, role, name)) { deny401(res); return; }

            db_run("DELETE FROM sessions WHERE token=?;", {bearer(req)});
            write_log("SUCCESS", "Logout: " + name);

            JObj o;
            o.str("message", "Logged out");
            res.set_content(o.str(), "application/json");
        });

        // ─── 9. [CQ8] Активные сессии текущего пользователя ─────────────────
        svr.Get("/api/v1.1/auth/my-sessions", [](const Request& req, Response& res) {
            string role, name;
            int uid = auth(req, role, name);
            if (!uid) { deny401(res); return; }

            string cur = bearer(req);
            JArr arr;
            for (auto& r : db_all(
                    "SELECT token,created_at,expires_at FROM sessions "
                    "WHERE user_id=? AND expires_at>? ORDER BY expires_at DESC;",
                    {to_string(uid), now_iso()})) {
                JObj o;
                // Полный токен чужой сессии не раскрываем — только маску.
                o.str("token", r[0].substr(0, 8) + "…" + r[0].substr(r[0].size() - 4));
                o.str("created_at", r[1]);
                o.str("expires_at", r[2]);
                o.raw("current", r[0] == cur ? "true" : "false");
                arr.add(o.str());
            }
            JObj rep;
            rep.str("username", name);
            rep.raw("sessions", arr.str());
            res.set_content(rep.str(), "application/json");
        });
    }
}
