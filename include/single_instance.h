#pragma once

#include <stdexcept>

/* Allows only one live object at a time: constructing a second one throws.
 * Once the first is destroyed, a new one can be made. Not thread-safe. */
class SingleInstance {
   public:
    SingleInstance() {
        if (is_alive) {
            throw std::logic_error{"Only one Chippie may be live at a time."};
        }
        is_alive = true;
    }

    ~SingleInstance() { is_alive = false; }

    SingleInstance(const SingleInstance&) = delete;
    SingleInstance& operator=(const SingleInstance&) = delete;

   private:
    inline static bool is_alive = false;  // shared by every SingleInstance
};
