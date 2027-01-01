// Crytek SSAO
// Based on "Finding Next Gen — CryEngine 2", Karol Mattsson, SIGGRAPH 2007.
// Reference implementation: https://learnopengl.com/Advanced-Lighting/SSAO
// https://raw.githubusercontent.com/JoeyDeVries/LearnOpenGL/refs/heads/master/src/5.advanced_lighting/9.ssao/9.ssao.fs
// Instead of reconstructing the position, it's just looked up from a gbuffer
// Also, the sample noise tecture is stored as a simple array instead

#include "globals.h"
#include "util.h"

#define MaxSamples 64
#define NoiseSamples 16
#define NoiseTileSize 4

struct SSAOConstants
{
    float   radius;                         // World-space sampling radius (meters)
    uint    numSamples;                     // Sample count — 8 (fast) to 32 (quality)
    float   bias;                           // Depth bias to prevent self-occlusion on flat surfaces (meters)
    float   strength;                       // AO multiplier: 1 = standard, higher = darker
    float4  sampleKernel[ MaxSamples ];     // Sample offsets in tangent space (x,y,z) and padding (w)
    float4  sampleNoise[ NoiseSamples ];    // Noise samples for dithering, padding in zw due to alignment
};

PS_LAYOUT_IMAGE_SHADER( Texture2D, SSAOConstants )

// localTextures[1] = resolved depth buffer
// localTextures[2] = view-space normal (G-buffer layer 0, octahedral-encoded in .ba)
// localTextures[3] = world-space position (G-buffer layer 1, SV_Target2 in prepass.ps.hlsl)


psOutput_t PSMain( vsToPsInterpolators input )
{
    const float2 uv = input.uv0.xy;
    const int2 pixelPos = int2( dimensions.xy * uv );

    psOutput_t output = (psOutput_t)0;

    const uint DepthImageIx = 1;
    const uint NormalImageIx = 2;
    const uint WorldPosImageIx = 3;

    const float depthP = localTextures[ DepthImageIx ].Load( int3( pixelPos, 0 ) ).r;

    // Skip sky
    if ( depthP <= 0.0f )
    {
        output.outColor = float4( 1.0f, 1.0f, 1.0f, 1.0f );
        return output;
    }

    const float4x4 view = views[ viewId ].viewMat;
    const float4x4 proj = views[ viewId ].projMat;

    const float3 worldPosP = localTextures[ WorldPosImageIx ].Load( int3( pixelPos, 0 ) ).xyz;
    const float3 P = mul( view, float4( worldPosP, 1.0f ) ).xyz;
    const float3 N = OctDecode( localTextures[ NormalImageIx ].SampleLevel( bilinearSamplerClampEdge, uv, 0 ).ba );

    // Randomize the sample kernel within screeen-space tiles to break up patterns
    const uint2 noiseCoord = uint2( pixelPos.x % NoiseTileSize, pixelPos.y % NoiseTileSize );
    const uint noiseIndex = noiseCoord.y * NoiseTileSize + noiseCoord.x;
    const float3 randomVec = float3( normalize( imageProcess.sampleNoise[ noiseIndex ].xy ), 0.0f );

    const float3 T = normalize( randomVec - N * dot( randomVec, N ) );
    const float3 B = cross( N, T );
    
    float occlusion = 0.0f;

    for ( uint i = 0; i < imageProcess.numSamples; ++i )
    {
        const float3 sample = imageProcess.sampleKernel[ i ].xyz;

        // Transform sample position into view space
        const float3 samplePos = P + ( sample.x * T + sample.y * B + sample.z * N ) * imageProcess.radius;

        // Project the sample into screen-space
        float4 sampleClip = mul( proj, float4( samplePos, 1.0f ) );
        sampleClip.xyz /= sampleClip.w;
        const float2 sampleUV = sampleClip.xy * 0.5f + 0.5f;

        const float depthS = localTextures[ DepthImageIx ].SampleLevel( bilinearSamplerClampEdge, sampleUV, 0 ).r;

        if ( depthS <= 0.0f ) {
            continue; // Sky behind the sample — skip
        }

        const float3 worldPosS = localTextures[ WorldPosImageIx ].SampleLevel( bilinearSamplerClampEdge, sampleUV, 0 ).xyz;
        const float3 S = mul( view, float4( worldPosS, 1.0f ) ).xyz;

        // Occlusion-Test
        const float coverage = ( S.z >= ( samplePos.z + imageProcess.bias ) ) ? 1.0f : 0.0f;

        // Compare depth range so distant objects aren't shadowed
        const float rangeCheck = smoothstep( 0.0f, 1.0f, imageProcess.radius / abs( P.z - S.z ) );
        occlusion += coverage * rangeCheck;
    }

    // Average samples
    const float ao = ( 1.0f - saturate( occlusion / imageProcess.numSamples ) );

    output.outColor = float4( pow( ao.xxx, imageProcess.strength ), 1.0f );
    output.outColor.a = 1.0f;
    return output;
}