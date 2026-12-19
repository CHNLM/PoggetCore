#pragma once
#include <charconv>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace PoggetCore::Personalization {
struct VectorPoint { double x=0,y=0; };
// A bounded, locale-independent point list, not SVG markup or executable code.
inline std::shared_ptr<const std::vector<VectorPoint>> ParseVectorPoints(std::wstring_view source) {
    if(source.empty() || source.size()>32768)throw std::runtime_error("path points require 2..512 x,y pairs");
    std::string ascii;ascii.reserve(source.size());
    for(const auto ch:source){if(ch>127)throw std::runtime_error("path points must use ASCII numbers");ascii+=static_cast<char>(ch);}
    auto points=std::make_shared<std::vector<VectorPoint>>();
    const char* cursor=ascii.data();const auto end=cursor+ascii.size();
    const auto space=[](char ch){return ch==' ' || ch=='\t' || ch=='\r' || ch=='\n';};
    const auto skip=[&]{while(cursor!=end && space(*cursor))++cursor;};
    const auto number=[&]{
        skip();double value=0;
        const auto parsed=std::from_chars(cursor,end,value);
        if(parsed.ec!=std::errc{} || parsed.ptr==cursor || !std::isfinite(value) || std::abs(value)>32768)
            throw std::runtime_error("path coordinates must be finite numbers in -32768..32768");
        cursor=parsed.ptr;return value;
    };
    skip();
    while(cursor!=end){
        if(points->size()>=512)throw std::runtime_error("path exceeds 512 points");
        const double x=number();skip();
        if(cursor==end || *cursor++!=',')throw std::runtime_error("path points require x,y pairs separated by whitespace");
        const double y=number();points->push_back({x,y});
        if(cursor!=end && !space(*cursor))throw std::runtime_error("path points require whitespace between pairs");
        skip();
    }
    if(points->size()<2)throw std::runtime_error("path requires at least two points");
    return points;
}
} // namespace PoggetCore::Personalization
