#ifndef __LOGLIB_H
#define __LOGLIB_H

#include <cstdio>
#include <ctime>
#include <string>

void        logPrintf(FILE* log, const char* format, ...) __attribute__((format(printf, 2, 3))); // stdout + log (if not nullptr, progress lines are skipped)
void        logFilePrintf(FILE* log, const char* format, ...) __attribute__((format(printf, 2, 3))); // log only (if not nullptr), progress lines are skipped
bool        isProgressLine(const char* text); // "#<n>/<n>..."

std::string makeTimestamp();
std::string makeDateTimestamp();
std::string formatTimeCustom(std::time_t t);
std::string formatTimeForPath(std::time_t t);

#endif // __LOGLIB_H
