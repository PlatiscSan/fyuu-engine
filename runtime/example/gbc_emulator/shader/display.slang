struct Constants {
	row_major float4x4 model_view_projection;
	float4 model_rows[3];
};
[[vk::push_constant]] ConstantBuffer<Constants> transforms;
[[vk::binding(0, 0)]] Texture2D<float4> image;
[[vk::binding(1, 0)]] SamplerState image_sampler;

struct Vertex {
	float4 position : SV_Position;
	float2 uv : TEXCOORD0;
};

[shader("vertex")]
Vertex vertex_main(float3 position : POSITION, float2 uv : TEXCOORD0) {
	Vertex result;
	result.position = mul(transforms.model_view_projection, float4(position, 1));
	result.uv = uv;
	return result;
}

[shader("fragment")]
float4 fragment_main(Vertex input) : SV_Target0 {
	return float4(image.SampleLevel(image_sampler, input.uv, 0).rgb, 1);
}
