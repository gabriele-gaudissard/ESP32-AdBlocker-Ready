#pragma once
// GitHub app-only OTA. The existing HTTP authentication protects these controls.
void firmwareUpdateInit();
void firmwareUpdateTick(bool timeSynced, bool listBusy);
bool firmwareUpdateControl(httpd_req_t* req, const char* command);
bool firmwareOtaAcquire();
void firmwareOtaRelease();
