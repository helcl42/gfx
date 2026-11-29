#include "Logger.h"

namespace gfx::common {

namespace {

    struct ThreadCallback {
        GfxLogCallback callback;
        void* userData;
    };
    thread_local ThreadCallback t_threadCallback{};

} // namespace

Logger& Logger::instance()
{
    static Logger s_instance;
    return s_instance;
}

Logger::Logger()
    : m_callback(nullptr)
    , m_userData(nullptr)
{
}

void Logger::setCallback(GfxLogCallback callback, void* userData)
{
    m_callback = callback;
    m_userData = userData;
}

void Logger::setThreadCallback(GfxLogCallback callback, void* userData)
{
    t_threadCallback = { callback, userData };
}

void Logger::log(GfxLogLevel level, const char* message)
{
    if (t_threadCallback.callback) {
        t_threadCallback.callback(level, message, t_threadCallback.userData);
    } else if (m_callback) {
        m_callback(level, message, m_userData);
    }
}

bool Logger::hasThreadCallback()
{
    return t_threadCallback.callback != nullptr;
}

} // namespace gfx::common
