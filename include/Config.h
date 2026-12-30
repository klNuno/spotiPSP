#pragma once
#define DEVICE_NAME "spotiPSP"
// By this Spotify tells devices apart: each console draws its own at its first
// start (Runtime.cpp). An account saved before that keeps this one.
#define FIRST_DEVICE_ID "74bca09726024a809e77550344d8a0b503f71fd1"
extern char deviceId[];
#define CLIENT_ID_ANDROID "65b708073fc0480ea92a077233ca87bd"
#define USER_AGENT "Spotify/8.6.84 iOS/15.1 (iPhone11,8)"
#define TLS_CA_BUNDLE "assets/cacert.pem"
#define CREDENTIALS_FILE_NAME "authBlob.json"
#define CONFIG_FILE_NAME "config.json"
