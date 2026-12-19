#pragma once

#include <string>
#include "json.hpp"

// using namespace std;
using json = nlohmann::json;

namespace IconGrid {
constexpr int CellSize = 95;
constexpr int DefaultColumns = 8;
constexpr int DefaultRows = 4;
constexpr int MinColumns = 2;
constexpr int MaxColumns = 12;
constexpr int MinRows = 2;
constexpr int MaxRows = 8;

inline int readCount(const json& settings, const char* key, int fallback, int minimum, int maximum) {
  const auto it = settings.find(key);
  if (it == settings.end() || !it->is_number_integer()) return fallback;
  if (*it < minimum) return minimum;
  if (*it > maximum) return maximum;
  return it->get<int>();
}
}

class Coordinate {
  public:
    int x;
    int y;

    Coordinate() = default;
    Coordinate(int x, int y) : x(x), y(y) {}

    json              toJson() const;
    static Coordinate fromJson(const json & j);
};

class Config {
  public:
    int         id;             //索引
    std::string fileOrigenPath; //在传入快捷方式的时候存储真正的文件路径
    std::string fileName;       //文件绝对路径
    std::string showName;       //显示名称
    std::string absolutePath;   //重复的绝对路径
    std::string creationTime;   //创建时间
    std::string lastMoveTime;   //修改时间
    Coordinate  coordinate;     //坐标
    bool        runAsAdmin = false; // 仅此图标请求管理员权限
    // int count;

    json          toJson() const;
    static Config fromJson(const json & j);
};
