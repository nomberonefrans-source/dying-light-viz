// Lens rain adapted from Heartfelt, Martijn Steinrucken (BigWings), 2017.
// N13 hash credited to Dave Hoskins. CC BY-NC-SA 3.0 Unported.
// https://creativecommons.org/licenses/by-nc-sa/3.0/

texture2D Scene : COLOR;
sampler2D Frame {
    Texture = Scene;
    AddressU = CLAMP; AddressV = CLAMP;
    MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = POINT;
};

uniform float LensRain < source = "dlviz_weather"; >;
uniform float Milliseconds < source = "timer"; >;
uniform float Sharpness <
    ui_type = "slider"; ui_min = 0.0; ui_max = 1.0; ui_step = 0.01;
    ui_label = "Edge sharpness";
> = 0.6;

static const float2 Pixel = float2(BUFFER_RCP_WIDTH, BUFFER_RCP_HEIGHT);

float3 CellHash(float cell)
{
    float3 p = frac(cell * float3(0.1031, 0.11369, 0.13787));
    p += dot(p, p.yzx + 19.19);
    return frac((p.xxy + p.yzz) * p.zyx);
}

float Pulse(float peak, float phase)
{
    return smoothstep(0.0, peak, phase) * (1.0 - smoothstep(peak, 1.0, phase));
}

float Beads(float2 uv, float time, float density)
{
    float2 grid = uv * 40.0;
    float2 id = floor(grid);
    float3 n = CellHash(dot(id, float2(107.45, 3543.654)));
    float2 delta = frac(grid) - 0.5 - (n.xy - 0.5) * 0.7;
    float height = 1.0 - smoothstep(0.0, 0.3, length(delta));
    return height * frac(n.z * 10.0) * Pulse(0.025, frac(time + n.z))
         * smoothstep(n.x - 0.1, n.x + 0.1, density);
}

float Rivulets(float2 uv, float time, float density)
{
    float2 grid = uv * float2(12.0, 2.0);
    grid.y += time * 1.5 + 2.0 * frac(sin(floor(grid.x) * 12345.564) * 7658.76);
    float3 n = CellHash(dot(floor(grid), float2(35.2, 2376.1)));
    float2 cell = frac(grid) - float2(0.5, 0.0);
    float x = n.x - 0.5;
    float wave = uv.y * 20.0;
    x = 0.7 * (x + sin(wave + sin(wave)) * (0.5 - abs(x)) * (n.z - 0.5));
    float y = 0.05 + 0.90 * Pulse(0.85, frac(time + n.z));
    float2 delta = cell - float2(x, y);
    float bulb = 1.0 - smoothstep(0.0, 0.4, length(delta * float2(1.0, 6.0)));
    float behind = smoothstep(-0.02, 0.02, delta.y);
    float taper = 1.0 - smoothstep(y, 1.0, cell.y);
    float trail = (1.0 - smoothstep(0.0, 0.14 * taper + 0.001, abs(delta.x))) * taper;
    float2 bead = float2(delta.x, 0.5 - frac(uv.y * 10.0));
    float satellites = 1.0 - smoothstep(0.0, 0.3, length(bead));
    float coverage = smoothstep(n.y - 0.08, n.y + 0.08, density);
    return coverage * (bulb + behind * (satellites * sqrt(taper) + 0.18 * trail));
}

float2 RefractRain(float2 uv)
{
    float2 aspect = float2(float(BUFFER_WIDTH) / BUFFER_HEIGHT, -1.0);
    float2 glass = (uv - 0.5) * aspect * 1.45;
    float time = Milliseconds * 0.0002;
    float height = Beads(glass, time, LensRain) + Rivulets(glass, time, LensRain);
    height = smoothstep(0.12, 1.0, height);
    // Heartfelt cheap normals. Convert the screen-space derivatives back
    // to glass-space slopes so drop refraction scales with screen height.
    float2 slope = float2(ddx(height), ddy(height)) * BUFFER_HEIGHT;
    float2 offset = clamp(slope * 0.00011, -0.012, 0.012);
    offset.x *= float(BUFFER_HEIGHT) / BUFFER_WIDTH;
    return saturate(uv + offset);
}

float Luma(float3 rgb) { return dot(rgb, float3(0.2126, 0.7152, 0.0722)); }

float4 Filter(float2 uv)
{
    float4 center = tex2Dlod(Frame, float4(uv, 0, 0));
    float3 left  = tex2Dlod(Frame, float4(uv - float2(Pixel.x, 0), 0, 0)).rgb;
    float3 right = tex2Dlod(Frame, float4(uv + float2(Pixel.x, 0), 0, 0)).rgb;
    float3 up    = tex2Dlod(Frame, float4(uv - float2(0, Pixel.y), 0, 0)).rgb;
    float3 down  = tex2Dlod(Frame, float4(uv + float2(0, Pixel.y), 0, 0)).rgb;
    float c = Luma(center.rgb);
    float2 first = c - float2(Luma(left), Luma(up));
    float2 next  = float2(Luma(right), Luma(down)) - c;
    float2 slope = first + next;
    float travel = dot(abs(first) + abs(next), float2(1, 1));
    // Reversals, isolated dots and alternating leaves have little net gradient.
    float coherence = saturate((abs(slope.x) + abs(slope.y)) / max(travel, 0.0001));
    float2 axis = abs(slope) / max(abs(slope.x) + abs(slope.y), 0.0001);
    float gain = smoothstep(0.55, 0.92, coherence) * smoothstep(0.025, 0.10, travel);
    // Attenuate inconsistent gradient direction between adjacent pixels in a quad.
    float instability = length(ddx(slope)) + length(ddy(slope));
    gain *= 1.0 - smoothstep(0.35, 1.2, instability / max(travel, 0.025));
    float correction = clamp(0.5 * dot(first - next, axis), -0.045, 0.045) * gain * Sharpness;
    float3 lo = min(center.rgb, min(min(left, right), min(up, down)));
    float3 hi = max(center.rgb, max(max(left, right), max(up, down)));
    return float4(clamp(center.rgb + correction, lo, hi), center.a);
}

void Fullscreen(uint id : SV_VertexID, out float4 position : SV_Position, out float2 uv : TEXCOORD0)
{
    uv = float2((id << 1) & 2, id & 2);
    position = float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
}

float4 Composite(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    [branch] if (LensRain > 0.0)
        uv = RefractRain(uv);
    return Filter(uv);
}

technique DyingLightViz {
    pass {
        VertexShader = Fullscreen;
        PixelShader = Composite;
    }
}
