#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "LoadedTypes.h"

namespace RB::ModelConverter
{
    inline bool SetError(std::string* error, const std::string& message)
    {
        if (error)
            *error = message;
        return false;
    }

    // Copies into a fixed size, null terminated char array. Fails if the string does not fit
    template<size_t N>
    bool CopyName(char (&dst)[N], const std::string& src)
    {
        std::memset(dst, 0, N);
        if (src.size() >= N)
            return false;

        std::memcpy(dst, src.data(), src.size());
        return true;
    }

    template<size_t N>
    std::string ReadName(const char (&src)[N])
    {
        return std::string(src, strnlen(src, N));
    }

    // Truncates a name so it fits the files
    inline std::string FitName(const std::string& name, size_t max_length = kMaxNameLength)
    {
        return name.size() > max_length ? name.substr(0, max_length) : name;
    }

    // Works for both the packed default types and user supplied math types
    inline Float3 MakeFloat3(float x, float y, float z)
    {
        Float3 v;
        v.x = x; v.y = y; v.z = z;
        return v;
    }

    inline Quaternion MakeQuaternion(float x, float y, float z, float w)
    {
        Quaternion q;
        q.x = x; q.y = y; q.z = z; q.w = w;
        return q;
    }

    // Simple growing buffer that hands out 16-byte aligned offsets from the start of the file
    class BlobWriter
    {
    public:
        explicit BlobWriter(size_t header_size) { m_Data.resize(header_size, 0); }

        template<typename T>
        uint64_t Append(const std::vector<T>& v)
        {
            return v.empty() ? 0 : Append(v.data(), sizeof(T) * v.size());
        }

        uint64_t Append(const void* data, size_t size)
        {
            while (m_Data.size() % 16 != 0)
                m_Data.push_back(0);

            const uint64_t offset = m_Data.size();
            const uint8_t* bytes = (const uint8_t*)data;
            m_Data.insert(m_Data.end(), bytes, bytes + size);
            return offset;
        }

        template<typename T>
        void WriteHeader(const T& header)
        {
            std::memcpy(m_Data.data(), &header, sizeof(T));
        }

        std::vector<uint8_t>& Data() { return m_Data; }

    private:
        std::vector<uint8_t> m_Data;
    };
}
