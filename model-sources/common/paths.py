"""Paths shared by the scripts in model-sources/."""
import os

COMMON = os.path.dirname(os.path.abspath(__file__))
SOURCES = os.path.dirname(COMMON)
MODELS = os.path.join(os.path.dirname(SOURCES), "models")   # finished .rbm files loaded by the game
FOKKER_BLEND = os.path.join(SOURCES, "aircraft", "fokker-e3", "fokker_e3.blend")
# Set the environment variable BLENDER if it is installed elsewhere.
BLENDER = os.environ.get("BLENDER", r"C:\Program Files\Blender Foundation\Blender 5.3\blender.exe")
