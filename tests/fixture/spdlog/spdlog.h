#pragma once
// Isolated test executable has no game logger.
namespace spdlog {
template<class... Args> void info(const char*, Args&&...) {}
template<class... Args> void warn(const char*, Args&&...) {}
}
