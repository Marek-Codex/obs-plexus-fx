// Neon Sobel Edge Detect
// Example shader for Plexus Custom Shader (OBS Plexus FX)
uniform float edge_gain <
    string label = "Edge Gain";
    string widget_type = "slider";
    float minimum = 0.5;
    float maximum = 8.0;
    float step = 0.1;
> = 2.8;

uniform float orig_blend <
    string label = "Original Underlay";
    string widget_type = "slider";
    float minimum = 0.0;
    float maximum = 1.0;
    float step = 0.02;
> = 0.25;

uniform float4 edge_color <
    string label = "Neon Edge Color";
    string widget_type = "color";
> = {0.235, 0.627, 1.0, 1.0};

float sample_luma(float2 uv)
{
    float3 c = image.Sample(textureSampler, saturate(uv)).rgb;
    return dot(c, float3(0.2126, 0.7152, 0.0722));
}

float4 mainImage(VertData v_in)
{
    float2 px = uv_pixel_interval;
    float tl = sample_luma(v_in.uv + float2(-px.x, -px.y));
    float tc = sample_luma(v_in.uv + float2( 0.0,  -px.y));
    float tr = sample_luma(v_in.uv + float2( px.x, -px.y));
    float ml = sample_luma(v_in.uv + float2(-px.x,  0.0));
    float mr = sample_luma(v_in.uv + float2( px.x,  0.0));
    float bl = sample_luma(v_in.uv + float2(-px.x,  px.y));
    float bc = sample_luma(v_in.uv + float2( 0.0,   px.y));
    float br = sample_luma(v_in.uv + float2( px.x,  px.y));

    float gx = -tl - 2.0 * ml - bl + tr + 2.0 * mr + br;
    float gy = -tl - 2.0 * tc - tr + bl + 2.0 * bc + br;
    float edge = saturate(sqrt(gx * gx + gy * gy) * edge_gain);

    float4 src = image.Sample(textureSampler, v_in.uv);
    float3 base_col = src.rgb * orig_blend;
    float3 rgb = saturate(base_col + edge_color.rgb * edge * edge_color.a);
    return float4(rgb, max(src.a, edge));
}
