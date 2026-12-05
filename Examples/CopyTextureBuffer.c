#include "Common.h"

static SDL_GPUTexture* OriginalTexture;
static SDL_GPUTexture* TextureCopy;

static Uint32 TextureWidth, TextureHeight;

static int Init(Context* context)
{
	int result = CommonInit(context, 0);
	if (result < 0)
	{
		return result;
	}

	// Load the image
	SDL_Surface *imageData = LoadImage("ravioli.bmp", 4);
	if (imageData == NULL)
	{
		SDL_Log("Could not load image data!");
		return -1;
	}

	TextureWidth = imageData->w;
	TextureHeight = imageData->h;

	// Create texture resources
	OriginalTexture = SDL_CreateGPUTexture(
		context->Device,
		&(SDL_GPUTextureCreateInfo){
			.type = SDL_GPU_TEXTURETYPE_2D,
			.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
			.width = imageData->w,
			.height = imageData->h,
			.layer_count_or_depth = 1,
			.num_levels = 1,
			.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER
		}
	);

	TextureCopy = SDL_CreateGPUTexture(
		context->Device,
		&(SDL_GPUTextureCreateInfo){
			.type = SDL_GPU_TEXTURETYPE_2D,
			.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
			.width = imageData->w,
			.height = imageData->h,
			.layer_count_or_depth = 1,
			.num_levels = 1,
			.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER
		}
	);

	SDL_GPUBuffer* TextureIntermediateBuffer = SDL_CreateGPUBuffer(
		context->Device,
		&(SDL_GPUBufferCreateInfo) {
			.usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, /* arbitrary */
			.size = imageData->w * imageData->h * 4
		}
	);

	SDL_GPUTransferBuffer* downloadTransferBuffer = SDL_CreateGPUTransferBuffer(
		context->Device,
		&(SDL_GPUTransferBufferCreateInfo) {
			.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD,
			.size = imageData->w * imageData->h * 4
		}
	);

	SDL_GPUTransferBuffer* uploadTransferBuffer = SDL_CreateGPUTransferBuffer(
		context->Device,
		&(SDL_GPUTransferBufferCreateInfo) {
			.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
			.size = imageData->w * imageData->h * 4
		}
	);

	Uint8* uploadTransferPtr = SDL_MapGPUTransferBuffer(
		context->Device,
		uploadTransferBuffer,
		false
	);
	SDL_memcpy(uploadTransferPtr, imageData->pixels, imageData->w * imageData->h * 4);
	SDL_UnmapGPUTransferBuffer(context->Device, uploadTransferBuffer);

	SDL_GPUCommandBuffer* cmdbuf = SDL_AcquireGPUCommandBuffer(context->Device);
	SDL_GPUCopyPass* copyPass = SDL_BeginGPUCopyPass(cmdbuf);

	// Upload original texture
	SDL_UploadToGPUTexture(
		copyPass,
		&(SDL_GPUTextureTransferInfo) {
			.transfer_buffer = uploadTransferBuffer,
			.offset = 0, /* Zeroes out the rest */
		},
		&(SDL_GPUTextureRegion){
			.texture = OriginalTexture,
			.w = imageData->w,
			.h = imageData->h,
			.d = 1
		},
		false
	);

	// Round trip copy to and from a GPU buffer
	SDL_CopyGPUTextureToBuffer(
		copyPass,
		&(SDL_GPUTextureRegion) {
			.texture = OriginalTexture,
			.w = imageData->w,
			.h = imageData->h,
			.d = 1
		},
		&(SDL_GPUTextureCopyInfo) {
			.buffer = TextureIntermediateBuffer,
			.offset = 0, /* Zeroes out the rest */
		},
		false
	);

	SDL_CopyGPUBufferToTexture(
		copyPass,
		&(SDL_GPUTextureCopyInfo) {
			.buffer = TextureIntermediateBuffer,
			.offset = 0, /* Zeroes out the rest */
		},
		&(SDL_GPUTextureRegion) {
			.texture = TextureCopy,
			.w = imageData->w,
			.h = imageData->h,
			.d = 1
		},
		false
	);

	SDL_EndGPUCopyPass(copyPass);

	// Download the original bytes from the copy
	copyPass = SDL_BeginGPUCopyPass(cmdbuf);

	SDL_DownloadFromGPUTexture(
		copyPass,
		&(SDL_GPUTextureRegion){
			.texture = TextureCopy,
			.w = imageData->w,
			.h = imageData->h,
			.d = 1
		},
		&(SDL_GPUTextureTransferInfo) {
			.transfer_buffer = downloadTransferBuffer,
			.offset = 0, /* Zeroes out the rest */
		}
	);

	SDL_EndGPUCopyPass(copyPass);

	SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmdbuf);
	SDL_WaitForGPUFences(context->Device, true, &fence, 1);
	SDL_ReleaseGPUFence(context->Device, fence);

	// Compare the original bytes to the copied bytes
	Uint8 *downloadedData = SDL_MapGPUTransferBuffer(
		context->Device,
		downloadTransferBuffer,
		false
	);

	if (SDL_memcmp(downloadedData, imageData->pixels, imageData->w * imageData->h * 4) == 0)
	{
		SDL_Log("SUCCESS! Original texture bytes and the downloaded bytes match!");
	}
	else
	{
		SDL_Log("FAILURE! Original texture bytes do not match downloaded bytes!");
	}

	SDL_UnmapGPUTransferBuffer(context->Device, downloadTransferBuffer);

	// Cleanup
	SDL_ReleaseGPUTransferBuffer(context->Device, downloadTransferBuffer);
	SDL_ReleaseGPUTransferBuffer(context->Device, uploadTransferBuffer);

	SDL_ReleaseGPUBuffer(context->Device, TextureIntermediateBuffer);

	SDL_DestroySurface(imageData);

	return 0;
}

static int Update(Context* context)
{
	return 0;
}

static int Draw(Context* context)
{
	SDL_GPUCommandBuffer* cmdbuf = SDL_AcquireGPUCommandBuffer(context->Device);
	if (cmdbuf == NULL)
	{
		SDL_Log("AcquireGPUCommandBuffer failed: %s", SDL_GetError());
		return -1;
	}

	SDL_GPUTexture* swapchainTexture;
	Uint32 w, h;
	if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmdbuf, context->Window, &swapchainTexture, &w, &h)) {
		SDL_Log("WaitAndAcquireGPUSwapchainTexture failed: %s", SDL_GetError());
		return -1;
	}

	if (swapchainTexture != NULL)
	{
		SDL_GPURenderPass* clearPass = SDL_BeginGPURenderPass(
			cmdbuf,
			(SDL_GPUColorTargetInfo[]){{
				.texture = swapchainTexture,
				.load_op = SDL_GPU_LOADOP_CLEAR,
				.store_op = SDL_GPU_STOREOP_STORE,
				.clear_color = { 0, 0, 0, 1 },
				.cycle = false
			}},
			1,
			NULL
		);
		SDL_EndGPURenderPass(clearPass);

		SDL_BlitGPUTexture(
			cmdbuf,
			&(SDL_GPUBlitInfo){
				.source.texture = OriginalTexture,
				.source.w = TextureWidth,
				.source.h = TextureHeight,
				.destination.texture = swapchainTexture,
				.destination.w = w / 2,
				.destination.h = h,
				.load_op = SDL_GPU_LOADOP_LOAD,
				.filter = SDL_GPU_FILTER_NEAREST
			}
		);

		SDL_BlitGPUTexture(
			cmdbuf,
			&(SDL_GPUBlitInfo){
				.source.texture = TextureCopy,
				.source.w = TextureWidth,
				.source.h = TextureHeight,
				.destination.texture = swapchainTexture,
				.destination.x = w / 2,
				.destination.w = w / 2,
				.destination.h = h,
				.load_op = SDL_GPU_LOADOP_LOAD,
				.filter = SDL_GPU_FILTER_NEAREST
			}
		);
	}

	SDL_SubmitGPUCommandBuffer(cmdbuf);

	return 0;
}

static void Quit(Context* context)
{
	SDL_ReleaseGPUTexture(context->Device, OriginalTexture);
	SDL_ReleaseGPUTexture(context->Device, TextureCopy);

	CommonQuit(context);
}

Example CopyTextureBuffer_Example = { "CopyTextureBuffer", Init, Update, Draw, Quit };
