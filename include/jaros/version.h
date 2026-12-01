/*
 * JarOS 0.4.0 - Project-wide version definitions.
 */
#ifndef JAROS_VERSION_H
#define JAROS_VERSION_H

#define JAROS_VERSION_MAJOR 0
#define JAROS_VERSION_MINOR 4
#define JAROS_VERSION_PATCH 0

#define JAROS_VERSION_STRING "0.4.0"
#define JAROS_CODENAME       "Live Ember"

#define JAROS_TAGLINE        "Independent Computing Environment"
#define JAROS_PROJECT_URL    "https://github.com/Daronely/JarOS"

/* compile-time build stamp (kernel `version` command) */
#define JAROS_BUILD_DATE     __DATE__ " " __TIME__

#endif /* JAROS_VERSION_H */
