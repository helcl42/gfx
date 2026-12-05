// Draws the destination region, sampling the matching source region
struct SourceRegion {
    uvMin: vec2f,
    uvMax: vec2f,
    depth: f32, // Normalized depth of the sampled slice of a 3D source
}

struct VertexOutput {
    @builtin(position) position: vec4f,
    @location(0) texCoord: vec2f,
}

@group(0) @binding(0) var srcTexture: texture_2d<f32>;
@group(0) @binding(1) var srcSampler: sampler;
@group(0) @binding(2) var<uniform> sourceRegion: SourceRegion;
@group(0) @binding(3) var srcTexture3D: texture_3d<f32>;

@vertex
fn vs_main(@builtin(vertex_index) vertexIndex: u32) -> VertexOutput {
    var output: VertexOutput;
    let x = f32((vertexIndex & 1u) << 1u) - 1.0;
    let y = 1.0 - f32((vertexIndex & 2u));
    output.position = vec4f(x, y, 0.0, 1.0);
    // Map vertex coordinates [0,1] to source region
    let uv = vec2f((x + 1.0) * 0.5, (1.0 - y) * 0.5);
    output.texCoord = mix(sourceRegion.uvMin, sourceRegion.uvMax, uv);
    return output;
}

@fragment
fn fs_main(input: VertexOutput) -> @location(0) vec4f {
    return textureSample(srcTexture, srcSampler, input.texCoord);
}

@fragment
fn fs_main3D(input: VertexOutput) -> @location(0) vec4f {
    return textureSample(srcTexture3D, srcSampler, vec3f(input.texCoord, sourceRegion.depth));
}
