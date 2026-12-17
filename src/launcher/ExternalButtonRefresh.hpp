#pragma once

#include <string_view>

namespace bettertools::launcher {

// The preloader supplies the VM in ModContext during the native module load.
// Keeping it here lets config callbacks call back into the launcher's overlay
// manager without depending on a private preloader header.
void setJavaVm(void* javaVm);

// Returns the JavaVM supplied by the preloader (null until the native module
// has been loaded). BetterF3's launcher-button refresh path uses this instead
// of caching the VM in a constructor, which runs before load() is called.
void* javaVm();

// The launcher keeps an ExternalButtonOverlay snapshot after it is created.
// Ask it to rebuild the BetterF3 button after its visibility setting changes.
void refreshExternalButtonsForModule(std::string_view moduleId);

} // namespace bettertools::launcher
