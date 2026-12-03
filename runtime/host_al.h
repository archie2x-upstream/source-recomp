// OpenAL de l'hôte : OpenAL.framework sur macOS et iOS, OpenAL Soft sur Linux.
#pragma once
#ifdef __APPLE__
#include <OpenAL/al.h>
#include <OpenAL/alc.h>
#else
#include <AL/al.h>
#include <AL/alc.h>
#endif
