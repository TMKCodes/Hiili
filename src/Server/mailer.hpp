#pragma once

#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>

namespace Tomulo {
    // Sends e-mail by handing it to a web address the server owner sets up (--mail-webhook): every mail is a POST of
    // {"to": "...", "subject": "...", "text": "..."} as JSON, and any answer in the 200s counts as sent. A relay can be a few
    // lines on a web host, a service such as Zapier or Make, or a mail provider's own API behind a small script. The sending
    // happens on a thread of its own: a slow relay never stalls the game.
    class Mailer {
        public:
            Mailer() = default;
            ~Mailer();
            Mailer(const Mailer&) = delete;
            Mailer& operator=(const Mailer&) = delete;
            // An http:// or https:// address; empty: no mail is sent. Starts the thread.
            void setWebhook(const std::string& url);
            bool enabled() const { return !webhook.empty(); }
            // Queues a mail. False: no relay set, or too many waiting (the queue holds 50).
            bool send(const std::string& to, const std::string& subject, const std::string& text);
            // The JSON text for a string: quotes, backslashes and control characters escaped.
            static std::string jsonString(const std::string& text);
        private:
            struct Mail {
                std::string to, subject, text;
            };
            std::string webhook;
            std::thread thread;
            std::mutex mutex;
            std::condition_variable wake;
            std::deque<Mail> queue;
            bool stopping = false;
            void loop();
    };
}
