#include "ZipExtract.hpp"

#include <zip.h>

#include <algorithm>
#include <cctype>

namespace darauble::connect {

namespace {

bool endsWithFit(std::string name) {
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    return name.size() > 4 && name.compare(name.size() - 4, 4, ".fit") == 0;
}

} // namespace

bool ExtractFitFromZip(const std::string& zipBytes, std::string& fitBytes,
                       std::string& entryName, std::string& error) {
    zip_error_t zerr;
    zip_error_init(&zerr);
    zip_source_t* src = zip_source_buffer_create(zipBytes.data(), zipBytes.size(), 0, &zerr);
    if (!src) {
        error = std::string("cannot read ZIP: ") + zip_error_strerror(&zerr);
        zip_error_fini(&zerr);
        return false;
    }
    zip_t* za = zip_open_from_source(src, ZIP_RDONLY, &zerr);
    if (!za) {
        error = std::string("not a valid ZIP archive: ") + zip_error_strerror(&zerr);
        zip_source_free(src);
        zip_error_fini(&zerr);
        return false;
    }
    zip_error_fini(&zerr);

    std::string names;
    bool ok = false;
    zip_int64_t n = zip_get_num_entries(za, 0);
    for (zip_int64_t i = 0; i < n && !ok; ++i) {
        zip_stat_t st;
        if (zip_stat_index(za, i, 0, &st) != 0 || !(st.valid & ZIP_STAT_NAME)) continue;
        std::string name = st.name;
        if (!endsWithFit(name)) {
            if (!names.empty()) names += ", ";
            names += name;
            continue;
        }
        zip_file_t* f = zip_fopen_index(za, i, 0);
        if (!f) {
            error = "cannot open " + name + " in ZIP";
            zip_close(za);
            return false;
        }
        std::string data;
        char buf[65536];
        zip_int64_t got;
        while ((got = zip_fread(f, buf, sizeof buf)) > 0) data.append(buf, static_cast<size_t>(got));
        zip_fclose(f);
        if (got < 0) {
            error = "cannot read " + name + " from ZIP";
            zip_close(za);
            return false;
        }
        fitBytes = std::move(data);
        entryName = name;
        ok = true;
    }
    zip_close(za);  // also frees src
    if (!ok) {
        error = "no FIT file in the archive" + (names.empty() ? std::string() : " (contains: " + names + ")");
    }
    return ok;
}

} // namespace darauble::connect
