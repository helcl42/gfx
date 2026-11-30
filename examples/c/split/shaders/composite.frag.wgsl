struct Uniforms {
    targetSize: vec2<f32>,
    vignette: f32,
}

@group(0) @binding(0) var imageSampler: sampler;
@group(0) @binding(1) var image: texture_2d<f32>;
@group(0) @binding(2) var<uniform> uniforms: Uniforms;

@fragment
fn main(@builtin(position) position: vec4<f32>) -> @location(0) vec4<f32> {
    // Framebuffer coordinates start at the top left on every backend, as the image's rows do
    let uv = position.xy / uniforms.targetSize;
    let color = textureSample(image, imageSampler, uv);
    let vignette = 1.0 - length(uv - 0.5) * uniforms.vignette;
    return vec4<f32>(color.rgb * vignette, 1.0);
}
