#pragma once
#ifdef __cplusplus
extern "C" {
#endif
const char* musickit_status(void);
const char* musickit_connect(void);
const char* musickit_open(void);
void musickit_free(const char* text);
#ifdef __cplusplus
}
#endif
