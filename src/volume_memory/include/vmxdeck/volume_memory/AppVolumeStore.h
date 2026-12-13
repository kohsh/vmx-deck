/**
 * @file AppVolumeStore.h
 * @ingroup vmxdeck_volume_memory
 * @brief Each app's last volume, kept in a small text file.
 */
#pragma once

/* ==== Standard Library Includes =========================================== */
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vmxdeck::volume_memory
{

/**
 * @brief Each app's last volume, by `appVolumeKey()`, kept in a text file.
 *
 * The file is a header line (`vmxdeck-app-volumes 1`) then one
 * `<volume>\t<key>` line per app, the volume in ten-thousandths (0 to
 * 10000), least recently changed first. It is replaced atomically (written
 * beside it, then renamed). Lines it can't read are skipped. At most
 * `kMaxEntries` apps are kept; the least recently changed is forgotten first.
 * Not thread-safe: one owner uses it.
 */
class AppVolumeStore
{
  public:
    /** @brief The most apps remembered. */
    static constexpr size_t kMaxEntries = 512U;

    /**
     * @brief Loads @p file, if it exists.
     * @param file Where volumes are kept; empty keeps them in memory only.
     */
    explicit AppVolumeStore(std::filesystem::path file);

    /** @brief Why the file could not be read, or empty. */
    [[nodiscard]] const std::string &loadError() const;

    /** @brief The volume remembered for @p key, if any. */
    [[nodiscard]] std::optional<float> find(const std::string &key) const;

    /**
     * @brief Remembers @p volume (clamped to 0 to 1) for @p key.
     * @return True if that changed what is remembered.
     */
    bool remember(const std::string &key, float volume);

    /** @brief How many apps are remembered. */
    [[nodiscard]] size_t size() const;

    /**
     * @brief Writes the file (nothing to do without one).
     * @param[out] error Why it failed, when it does.
     * @return True on success.
     */
    bool save(std::string &error) const;

  private:
    /** @brief Reads the file into `m_entries`. */
    void load();

    std::filesystem::path m_file;
    std::string           m_loadError;
    /** @brief (key, volume), least recently changed first. */
    std::vector<std::pair<std::string, float>> m_entries;
};

} // namespace vmxdeck::volume_memory
