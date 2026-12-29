// TEMPLATE for mqtt_secrets.h (same folder, git-ignored): the MQTT broker and its login.
//   cp mqtt_secrets.example.h mqtt_secrets.h
// Same names as in the other projects' src/secrets.h. The broker must speak TLS on port
// 8883 with a Let's Encrypt certificate, as HiveMQ Cloud does. Without this file the
// firmware builds, but reports nothing.
#pragma once

static const char *MQTT_HOST = "xxxxxxxx.s1.eu.hivemq.cloud";
static const char *MQTT_USER = "user";
static const char *MQTT_PASS = "password";
