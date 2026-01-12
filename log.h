// SPDX-FileCopyrightText: 2022 Ivan Matveev <imatveev13@yandex.ru>
// SPDX-License-Identifier: MIT

#ifndef LOG_H
#define LOG_H

#include <pthread.h> // pthread_self()

#include <gst/gst.h>

#define LOG(format, ...) do{ \
				g_print(\
					"%s:%s:%d:%ju:" \
					format "\n", \
                    __FILE__, \
					__FUNCTION__, \
					__LINE__, \
                    pthread_self(), \
					##__VA_ARGS__); \
				}while(0)

#ifdef __cplusplus
#include <sstream>
#define LOGPP(X) do{ std::stringstream ss; ss << X; LOG("%s", ss.str().c_str()); }while(0);
#endif // __cplusplus

#endif  // LOG_H
