//
// Created by pavlo on 6/14/26.
//

#ifndef VISION_NEW_CPP_CSVLIB_H
#define VISION_NEW_CPP_CSVLIB_H
#include <string>

std::string csvEscape(const std::string& s);
std::string boolCsv(bool v);
// fixed-point with the given decimals, empty for NaN
std::string doubleCsv(double v, int decimals);


#endif //VISION_NEW_CPP_CSVLIB_H
