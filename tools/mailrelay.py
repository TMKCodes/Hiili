#!/usr/bin/env python3
"""A mail relay for HiiliServer --mail-webhook, for tests and as a starting point.

  python tools/mailrelay.py 8099 mails.txt              writes every mail it is sent to mails.txt (nothing is sent anywhere)
  python tools/mailrelay.py 8099 mails.txt smtp.example.com 587 USER PASSWORD FROM
  python tools/mailrelay.py 8099 -              SMTP details from MAILRELAY_SMTP_HOST, _PORT (587), _USER, _PASSWORD, _FROM
                                                 (hiili-server-linux.sh starts it this way); "-" records nothing

The server POSTs {"to": ..., "subject": ..., "text": ...}. With the SMTP arguments the relay sends a real mail over STARTTLS;
without them it only records the mail. Listens on 127.0.0.1 only, unless MAILRELAY_BIND is set (MAILRELAY_BIND=0.0.0.0 for
every interface). The relay has no password: anyone who can reach it can send mail as FROM, so open it to a trusted network only.
"""
import json
import os
import smtplib
import sys
from email.message import EmailMessage
from http.server import BaseHTTPRequestHandler, HTTPServer

port, record = int(sys.argv[1]), sys.argv[2]
smtp = sys.argv[3:]
if not smtp and os.environ.get("MAILRELAY_SMTP_HOST"):
    env = os.environ
    smtp = [env["MAILRELAY_SMTP_HOST"], env.get("MAILRELAY_SMTP_PORT", "587"), env["MAILRELAY_SMTP_USER"],
            env["MAILRELAY_SMTP_PASSWORD"], env.get("MAILRELAY_SMTP_FROM", env["MAILRELAY_SMTP_USER"])]


class Relay(BaseHTTPRequestHandler):
    def do_POST(self):
        body = self.rfile.read(int(self.headers.get("Content-Length", "0")))
        try:
            mail = json.loads(body)
            if smtp:
                message = EmailMessage()
                message["From"], message["To"], message["Subject"] = smtp[4], mail["to"], mail["subject"]
                message.set_content(mail["text"])
                with smtplib.SMTP(smtp[0], int(smtp[1])) as server:
                    server.starttls()
                    server.login(smtp[2], smtp[3])
                    server.send_message(message)
            if record != "-":
              with open(record, "a", encoding="utf-8") as out:
                out.write("To: %s\nSubject: %s\n%s\n\n" % (mail["to"], mail["subject"], mail["text"]))
            self.send_response(200)
        except Exception as error:
            print("mail failed:", error, file=sys.stderr)
            self.send_response(500)
        self.end_headers()

    def log_message(self, *args):
        pass


bind = os.environ.get("MAILRELAY_BIND", "127.0.0.1")
HTTPServer((bind, port), Relay).serve_forever()
