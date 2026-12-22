// Interface language. Text in the source is English. T() returns the Turkish version when Turkish is selected.
#pragma once
#include <string>
extern bool english;
const wchar_t* T(const wchar_t* tr);
std::wstring Ts(const std::string& utf8);                         // status and error text from the data layer
std::wstring Tf(const wchar_t* tr, const std::wstring& a);        // pattern containing %s
