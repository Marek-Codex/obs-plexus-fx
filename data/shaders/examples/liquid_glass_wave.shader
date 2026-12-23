// Liquid Glass Wave
// Example shader for Plexus Custom Shader (OBS Plexus FX)
uniform float wave_amp <
    string label = "Wave Amplitude";
    string widget_type = "slider";
    float minimum = 0.0;
    float maximum = 0.06;
    float step = 0.001;
> = 0.014;

uniform float wave_freq <
    string label = "Wave Frequency";
    string widget_type = "slider";
    float minimum = 2.0;
    float maximum = 36.0;
    float step = 0.5;
> = 14.0;

uniform float wave_speed <
    string label = "Wave Speed";
    string widget_type = "slider";
    float minimum = 0.0;
    float maximum = 8.0;
    float step = 0.1;
> = 2.4;

uniform float refract_split <
    string label = "Chromatic Split";
    string widget_type = "slider";
    float minimum = 0.0;
    float maximum = 1.0;
    float step = 0.02;
> = 0.35;

float4 mainImage(VertData v_in)
{
    float t = elapsed_time * wave_speed;
    float dx = sin(v_in.uv.y * wave_freq + t) * wave_amp;
    float dy = cos(v_in.uv.x * wave_freq * 0.85 - t * 0.8) * wave_amp * 0.7;
    float2 uvc = saturate(v_in.uv + float2(dx, dy));
    float2 split = float2(dx, dy) * refract_split;

    float4 sc = image.Sample(textureSampler, uvc);
    float r = image.Sample(textureSampler, saturate(uvc + split)).r;
    float b = image.Sample(textureSampler, saturate(uvc - split)).b;
    return float4(r, sc.g, b, sc.a);
}
