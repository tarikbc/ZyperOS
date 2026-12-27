CHECKS += check-coreopts-vulkan
#| Core Settings over a PSP game whose Vulkan start crashed (src/vkstart.h), the page itself with a
#| real settings store: its row says OpenGL, which is what runs, one press to Vulkan lets that
#| game's note go and no other's, Reset Core Settings is live and lets it go too, a second crash
#| brings it back, a write that fails leaves the note and the row, and OpenGL chosen by hand is
#| for every PSP game
