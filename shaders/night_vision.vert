#version 330 core
// Fullscreen quad for the night-vision presentation pass. Matches the UI VAO
// layout (location 0 = NDC position, location 1 = texture coordinate); the
// copied frame is upright under this mapping, so scanlines and grain land on
// the right rows.
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec2 aTexCoord;
out vec2 vTexCoord;
void main() {
   gl_Position = vec4(aPos, 0.0, 1.0);
   vTexCoord = aTexCoord;
}
