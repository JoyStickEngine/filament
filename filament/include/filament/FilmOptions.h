/*
 * Copyright (C) 2026 JoyStickEngine
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

//! \file

#ifndef TNT_FILAMENT_FILMOPTIONS_H
#define TNT_FILAMENT_FILMOPTIONS_H

/** JoyStickEngine: this Filament has View::setFilmOptions(). Upstream has not. */
#define JOYSTICK_FILAMENT_FILM_GRAIN 1
#define JOYSTICK_FILAMENT_COLOR_FRINGE 1

namespace filament {

/**
 * JoyStickEngine: effects of film and lens that are part of the color grading pass.
 * An effect with a strength of 0 is off and costs nothing but a branch.
 */
struct FilmOptions {
    /** strength of the film grain, between 0 (off) and 1 */
    float grain = 0.0f;
    /** size of a grain in pixels of the rendered image, between 1 and 8 */
    float grainSize = 1.0f;
    /** how much less grain bright areas get, between 0 (the same everywhere) and 1 (none in white) */
    float grainResponse = 0.8f;
    /**
     * strength of the color fringes of a cheap lens (chromatic aberration), between 0 (off) and 1.
     * They grow from nothing in the middle of the image to the corners. Bloom has none.
     * Needs neighbouring pixels, so color grading cannot be a subpass while it is on.
     */
    float fringe = 0.0f;
};

} // namespace filament

#endif // TNT_FILAMENT_FILMOPTIONS_H
