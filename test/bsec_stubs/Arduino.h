#pragma once
#include <cmath>
#include <cstdint>
#include <string>
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <iostream>
using std::max;
class String {
    std::string data_;
public:
    String() = default;
    String(const char *s) : data_(s ? s : "") {}
    String(const std::string &s) : data_(s) {}
    String(const String &) = default;
    String(String &&) = default;
    String &operator=(const String &) = default;
    String &operator=(const char *s) { data_ = s; return *this; }
    String(int x) : data_(std::to_string(x)) {}
    String(unsigned int x) : data_(std::to_string(x)) {}
    String(long x) : data_(std::to_string(x)) {}
    String(unsigned long x) : data_(std::to_string(x)) {}
    String(float x) { toFloat(x,2); }
    String(double x) { toFloat(x,2); }
    String(float x, unsigned int p) { toFloat(x,p); }
    String(double x, unsigned int p) { toFloat(x,p); }
    void toFloat(double x,unsigned int p) {std::ostringstream os;os<<std::fixed<<std::setprecision(p)<<x;data_=os.str();}
    void reserve(size_t n) { data_.reserve(n); }
    size_t length() const { return data_.length(); }
    char operator[](size_t i) const { return data_.at(i); }
    const char *c_str() const { return data_.c_str(); }
    const std::string &str() const { return data_; }
    String &operator+=(char x) { data_ += x;return *this; }
    String &operator+=(const char *x) { data_ += x;return *this; }
    String &operator+=(const String &x) { data_ += x.data_;return *this; }
    friend String operator+(String a,const String &b) {a+=b;return a;}
};
constexpr int ADC_11db = 0;
inline void analogSetPinAttenuation(int,int) {}
inline uint32_t mockSoundMv = 1000;
inline uint32_t analogReadMilliVolts(int) {return mockSoundMv;}
inline void delay(int) {}
struct MockSerial {template<class T> void print(const T &) {} template<class T> void println(const T &) {}};
inline MockSerial Serial;
inline uint32_t mockMillis=0;
inline uint32_t millis(){return mockMillis;}
