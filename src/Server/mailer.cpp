#include "mailer.hpp"

#include <cstdio>
#include <iostream>

#include "Net/http.hpp"

namespace Tomulo {
    Mailer::~Mailer() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        wake.notify_all();
        if (thread.joinable()) {
            thread.join();
        }
    }
    void Mailer::setWebhook(const std::string& url) {
        webhook = url;
        if (!url.empty() && !thread.joinable()) {
            thread = std::thread([this] { loop(); });
        }
    }
    bool Mailer::send(const std::string& to, const std::string& subject, const std::string& text) {
        if (webhook.empty()) {
            return false;
        }
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (queue.size() >= 50) {
                return false;
            }
            queue.push_back(Mail{to, subject, text});
        }
        wake.notify_one();
        return true;
    }
    std::string Mailer::jsonString(const std::string& text) {
        std::string out = "\"";
        for (unsigned char c : text) {
            switch (c) {
                case '"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (c < 0x20) {
                        char escape[8];
                        std::snprintf(escape, sizeof(escape), "\\u%04x", c);
                        out += escape;
                    } else {
                        out += static_cast<char>(c);
                    }
            }
        }
        return out + "\"";
    }
    void Mailer::loop() {
        std::unique_lock<std::mutex> lock(mutex);
        while (true) {
            wake.wait(lock, [this] { return stopping || !queue.empty(); });
            if (stopping) {
                return;
            }
            Mail mail = std::move(queue.front());
            queue.pop_front();
            lock.unlock();
            const std::string body = "{\"to\":" + jsonString(mail.to) + ",\"subject\":" + jsonString(mail.subject) + ",\"text\":" + jsonString(mail.text) + "}";
            int status = 0;
            std::string response, error;
            if (!Net::httpRequest("POST", webhook, &body, 15, status, response, error) || status < 200 || status > 299) {
                // (The address is not printed: it may hold a secret.)
                std::cout << "[server] mail to an account failed: " << (error.empty() ? "the relay answered " + std::to_string(status) : error) << std::endl;
            }
            lock.lock();
        }
    }
}
