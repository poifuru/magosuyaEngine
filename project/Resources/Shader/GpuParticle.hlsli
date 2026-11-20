struct VertexShaderOutput
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD0;
    float4 color : COLOR0;
};

// エミッターの構造体
struct EmitterForGPU
{
    float3 position; // 位置
    uint emitCount; // 出現させる数
    
    float3 direction; // 向き
    float spreadAngle; // 放出方向
    
    float3 boxSize; // エミッター自体の大きさ
    uint shape; // 0:点 1:球 2:箱 3:円錐
    
    float3 acceleration; // 加速度
    float drag; // 重力や空気抵抗
    
    float4 startColor; // 出現したときの色
    
    float4 endColor; // 消滅するときの色
    
    float2 lifeTime; // 寿命
    float2 speed; // スピードの範囲(x:下限 y:上限)
    
    float2 startSize; // 出現したときの大きさ
    float endSize; // 消滅するときの大きさ
    float radius; // 半径
    
    float deltaTime; // デルタタイム
    uint randomSeed; // ランダムシード
    uint maxCount; // 最大数
    float padding;
};

// パーティクルの構造体
struct GPUParticle
{
    float3 position;
    float age;
    
    float3 velocity;
    float lifeTime;
    
    float4 color;
    
    float size;
    float rotation;
    float rotationSpeed;
    float alive;
};

// パーティクル描画用の構造体
struct ParticleDraw
{
    float4x4 viewProjection;
    
    float3 cameraRight;
    float size;
    
    float3 cameraUp;
    float padding;
    
    float4 startColor;
    
    float4 endColor;
    
    float endSize;
    float3 padding2;
};

// CPUから送るインデックス
struct PushIndices
{
    uint particleSrv;
    uint textureIndex;
};

// PCGハッシュ：整数をよく混ぜて、見た目ランダムな整数にする
uint PCGHash(uint v)
{
    uint state = v * 747796405u + 2891336453u;
    uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

// 呼ぶたびに seed を更新して 0〜1 を返す
float Random01(inout uint seed)
{
    seed = PCGHash(seed);
    return float(seed) / 4294967295.0;
}

// 半径 1 の球の中のランダムな点
float3 RandomInSphere(inout uint seed)
{
    float3 p;
    p.x = Random01(seed) * 2.0 - 1.0;
    p.y = Random01(seed) * 2.0 - 1.0;
    p.z = Random01(seed) * 2.0 - 1.0;
    return normalize(p) * pow(Random01(seed), 1.0 / 3.0); // 中心に偏らないように
}

// 軸 n に垂直な2本の軸 t, b を作る（n は正規化済み）
void MakeBasis(float3 n, out float3 t, out float3 b)
{
    float3 up = (abs(n.y) < 0.999) ? float3(0, 1, 0) : float3(1, 0, 0);
    t = normalize(cross(up, n));
    b = cross(n, t);
}

// 軸 axis を中心に、半角 halfAngle（ラジアン）の円錐の中のランダムな向き
// cos を一様に取るのがポイント（角度を一様に取ると軸のまわりに偏る）
float3 RandomInCone(float3 axis, float halfAngle, inout uint seed)
{
    float cosTheta = lerp(1.0, cos(halfAngle), Random01(seed));
    float sinTheta = sqrt(saturate(1.0 - cosTheta * cosTheta));
    float phi = Random01(seed) * 6.2831853;
    float3 t, b;
    MakeBasis(axis, t, b);
    return t * (cos(phi) * sinTheta) + b * (sin(phi) * sinTheta) + axis * cosTheta;
}

// 半径 1 の円盤（軸に垂直）の中のランダムな点。r には中心からの距離（0〜1）を返す
float3 RandomInDisk(float3 axis, inout uint seed, out float r)
{
    r = sqrt(Random01(seed)); // sqrt で面積が一様になる（中心に偏らない）
    float phi = Random01(seed) * 6.2831853;
    float3 t, b;
    MakeBasis(axis, t, b);
    return t * (cos(phi) * r) + b * (sin(phi) * r);
}
