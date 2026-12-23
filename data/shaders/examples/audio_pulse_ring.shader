// Audio-Reactive #3CA0FF Pulse Ring
// Example shader for Plexus Custom Shader (OBS Plexus FX)
uniform float ring_radius <
    string label = "Ring Radius";
    string widget_type = "slider";
    float minimum = 0.08;
    float maximum = 0.48;
    float step = 0.01;
> = 0.28;

uniform float ring_thickness <
    string label = "Ring Thickness";
    string widget_type = "slider";
    float minimum = 0.004;
    float maximum = 0.08;
    float step = 0.002;
> = 0.018;

uniform float audio_react <
    string label = "Audio Pulse Strength";
    string widget_type = "slider";
    float minimum = 0.0;
    float maximum = 3.0;
    float step = 0.05;
> = 1.25;

uniform float4 ring_color <
    string label = "Ring Color";
    string widget_type = "color";
> = {0.235, 0.627, 1.0, 1.0};

float4 mainImage(VertData v_in)
{
    float4 src = image.Sample(textureSampler, v_in.uv);
    float2 p = v_in.uv - 0.5;
    float aspect = uv_size.x / max(uv_size.y, 1.0);
    p.x *= aspect;

    float d = length(p);
    float pulse = audio_rms * audio_react * 0.14 + 0.015 * sin(elapsed_time * 3.0);
    float r = ring_radius + pulse;
    float dist = abs(d - r);

    float core = saturate(1.0 - dist / max(ring_thickness, 0.001));
    float glow = exp(-dist * 26.0) * (0.45 + audio_peak * audio_react * 0.85);
    float wave = 0.85 + 0.15 * sin(atan2(p.y, p.x) * 12.0 + elapsed_time * 4.0);
    float energy = saturate((core * 1.1 + glow * 0.75) * wave) * ring_color.a;

    float3 rgb = src.rgb + ring_color.rgb * energy;
    float a = saturate(max(src.a, energy * 0.9));
    return float4(saturate(rgb), a);
}
