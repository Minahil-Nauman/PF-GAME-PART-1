# ============================================================
#  Makefile  –  Build Instructions for Rush Hour (Windows UCRT64)
#
#  How to use:
#    make          ->  compile and link the game (creates ./game.exe)
#    make clean    ->  delete compiled files and start fresh
# ============================================================

# Compiler flags:
#   -g3   -> include debug information (useful for finding bugs)
#   -Wall -> show all compiler warnings
CXXFLAGS = -g3 -Wall -fmessage-length=0

# Object files produced by compiling each .cpp source file
OBJS = util.o game.o

# Windows UCRT64 libraries needed to link:
#   -lglew32    -> GLEW (OpenGL extension loading)
#   -lfreeglut  -> FreeGLUT (window creation and input on Windows)
#   -lglu32     -> OpenGL Utility Library (Windows)
#   -lopengl32  -> OpenGL core graphics (Windows)
#   -lfreeimage -> image loading (for ReadImage)
#   -pthread    -> multi-threading support
LIBS = -lglew32 -lfreeglut -lglu32 -lopengl32 -lfreeimage -lgdi32 -luser32 -pthread

# Name of the final Windows executable
TARGET = game.exe

# Default build target: compile object files, then link into ./game.exe
$(TARGET): $(OBJS)
	$(CXX) -o $(TARGET) $(OBJS) $(LIBS)

all: $(TARGET)

# Remove compiled files so you can do a clean rebuild
clean:
	rm -f $(OBJS) $(TARGET)