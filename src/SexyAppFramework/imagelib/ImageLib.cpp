/*
 * Portions of this file are based on the PopCap Games Framework
 * Copyright (C) 2005-2009 PopCap Games, Inc.
 *
 * Copyright (C) 2026 Zhou Qiankang <wszqkzqk@qq.com>
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later AND LicenseRef-PopCap
 *
 * This file is part of PvZ-Portable.
 *
 * PvZ-Portable is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * PvZ-Portable is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with PvZ-Portable. If not, see <https://www.gnu.org/licenses/>.
 */

#define XMD_H

#include "Lawn/System/EgyptSandstormSystem.h"
#include "graphics/MemoryImage.h"
#include "graphics/GLInterface.h"
#include "SexyAppBase.h"
#include "Common.h"
#include "FileSystem.h"
#include "ImageLib.h"
#include "png.h"
#include <math.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <memory>
#include <string_view>
#include "paklib/PakInterface.h"
#include <SDL3/SDL_system.h>
#include <SDL3/SDL_filesystem.h>
#include <algorithm>
#include <climits>
#include <mutex>
#include <unordered_map>
#include <vector>

extern "C"
{
#include "jpeglib.h"
#include "jerror.h"
}

using namespace ImageLib;
using namespace std::string_view_literals;

Image::Image()
{
	mWidth = 0;
	mHeight = 0;
}

Image::~Image() = default;

int	Image::GetWidth()
{
	return mWidth;
}

int	Image::GetHeight()
{
	return mHeight;
}

uint32_t* Image::GetBits()
{
	return mBits.get();
}

// PNG Pak Support

static void png_pak_read_data(png_structp png_ptr, png_bytep data, png_size_t length)
{
	png_size_t check;

	/* fread() returns 0 on error, so it is OK to store this in a png_size_t
	* instead of an int, which is what fread() actually returns.
	*/
	check = (png_size_t)p_fread(data, (png_size_t)1, length,
		(PFILE*)png_get_io_ptr(png_ptr));

	if (check != length)
	{
		png_error(png_ptr, "Read Error");
	}
}

static Image* GetPNGImage(PFILE* fp, int theExpectedWidth, int theExpectedHeight)
{
	png_structp png_ptr;
	png_infop info_ptr;
	png_uint_32 width, height;

	png_ptr = png_create_read_struct(PNG_LIBPNG_VER_STRING,
	  nullptr, nullptr, nullptr);
	if (png_ptr == nullptr)
	{
		p_fclose(fp);
		return nullptr;
	}

	if (theExpectedWidth > 0)
		png_set_error_fn(png_ptr, nullptr,
			[](png_structp thePng, png_const_charp) { png_longjmp(thePng, 1); },
			[](png_structp, png_const_charp) {});
	png_set_read_fn(png_ptr, (png_voidp)fp, png_pak_read_data);

	/* Allocate/initialize the memory for image information.  REQUIRED. */
	info_ptr = png_create_info_struct(png_ptr);
	if (info_ptr == nullptr)
	{
		p_fclose(fp);
		png_destroy_read_struct(&png_ptr, (png_infopp)nullptr, (png_infopp)nullptr);
		return nullptr;
	}

   /* Set error handling if you are using the setjmp/longjmp method (this is
    * the normal method of doing things with libpng).  REQUIRED unless you
    * set up your own error handlers in the png_create_read_struct() earlier.
    */

	// must be volatile: assigned after setjmp, read in the error path after longjmp
	png_bytep* volatile row_pointers = nullptr;
	uint32_t* volatile aBits = nullptr;

	if (setjmp(png_jmpbuf(png_ptr)))
	{
		/* Free all of the memory associated with the png_ptr and info_ptr */
		png_destroy_read_struct(&png_ptr, &info_ptr, (png_infopp)nullptr);
		p_fclose(fp);
		delete[] (png_bytep*)row_pointers;
		delete[] (uint32_t*)aBits;
		/* If we get here, we had a problem reading the file */
		return nullptr;
	}

	png_read_info(png_ptr, info_ptr);
	png_get_IHDR(png_ptr, info_ptr, &width, &height, nullptr, nullptr,
	   nullptr, nullptr, nullptr);

	if (theExpectedWidth > 0 &&
		(width != static_cast<unsigned>(theExpectedWidth) || height != static_cast<unsigned>(theExpectedHeight)))
		png_error(png_ptr, "Unexpected override dimensions");

	png_set_strip_16(png_ptr);
	png_set_expand(png_ptr);
	if constexpr (std::endian::native == std::endian::big)
	{
		png_set_filler(png_ptr, 0xff, PNG_FILLER_BEFORE);
	}
	else
	{
		png_set_filler(png_ptr, 0xff, PNG_FILLER_AFTER);
		png_set_bgr(png_ptr);
	}
	png_set_palette_to_rgb(png_ptr);
	png_set_gray_to_rgb(png_ptr);
	png_set_interlace_handling(png_ptr);
	png_read_update_info(png_ptr, info_ptr);
	if (png_get_rowbytes(png_ptr, info_ptr) != static_cast<size_t>(width) * 4)
		png_error(png_ptr, "Unexpected image row size");

	row_pointers = new png_bytep[height];
	aBits = new uint32_t[static_cast<size_t>(width) * height + 1];
	for (uint i = 0; i < height; i++)
	{
		row_pointers[i] = (png_bytep)(aBits + i*width);
	}
	png_read_image(png_ptr, row_pointers);

	/* read rest of file, and get additional chunks in info_ptr - REQUIRED */
	png_read_end(png_ptr, info_ptr);

	/* clean up after the read, and free any memory allocated - REQUIRED */
	png_destroy_read_struct(&png_ptr, &info_ptr, (png_infopp)nullptr);

	/* close the file */
	p_fclose(fp);
	delete[] row_pointers;

	Image* anImage = new Image();
	anImage->mWidth = width;
	anImage->mHeight = height;
	anImage->mBits.reset(aBits);

	return anImage;
}

static Image* GetTGAImage(PFILE* aTGAFile, int theExpectedWidth, int theExpectedHeight)
{
	if (!aTGAFile->mEntryBytes.empty() && aTGAFile->mEntryBytes.size() < 18)
	{
		p_fclose(aTGAFile);
		return nullptr;
	}

	uint8_t aHeaderIDLen;
	p_fread(&aHeaderIDLen, sizeof(uint8_t), 1, aTGAFile);

	uint8_t aColorMapType;
	p_fread(&aColorMapType, sizeof(uint8_t), 1, aTGAFile);

	uint8_t anImageType;
	p_fread(&anImageType, sizeof(uint8_t), 1, aTGAFile);

	uint16_t aFirstEntryIdx;
	p_fread(&aFirstEntryIdx, sizeof(uint16_t), 1, aTGAFile);
	aFirstEntryIdx = Sexy::FromLE16(aFirstEntryIdx);

	uint16_t aColorMapLen;
	p_fread(&aColorMapLen, sizeof(uint16_t), 1, aTGAFile);
	aColorMapLen = Sexy::FromLE16(aColorMapLen);

	uint8_t aColorMapEntrySize;
	p_fread(&aColorMapEntrySize, sizeof(uint8_t), 1, aTGAFile);

	uint16_t anXOrigin;
	p_fread(&anXOrigin, sizeof(uint16_t), 1, aTGAFile);
	anXOrigin = Sexy::FromLE16(anXOrigin);

	uint16_t aYOrigin;
	p_fread(&aYOrigin, sizeof(uint16_t), 1, aTGAFile);
	aYOrigin = Sexy::FromLE16(aYOrigin);

	uint16_t anImageWidth = 0;
	p_fread(&anImageWidth, sizeof(uint16_t), 1, aTGAFile);
	anImageWidth = Sexy::FromLE16(anImageWidth);

	uint16_t anImageHeight = 0;
	p_fread(&anImageHeight, sizeof(uint16_t), 1, aTGAFile);
	anImageHeight = Sexy::FromLE16(anImageHeight);

	uint8_t aBitCount = 32;
	p_fread(&aBitCount, sizeof(uint8_t), 1, aTGAFile);

	uint8_t anImageDescriptor = 8 | (1<<5);
	p_fread(&anImageDescriptor, sizeof(uint8_t), 1, aTGAFile);

	if (anImageWidth == 0 || anImageHeight == 0 || (aBitCount != 32) ||
		(anImageDescriptor != (8 | (1<<5))) ||
		(theExpectedWidth > 0 &&
		 (anImageWidth != theExpectedWidth || anImageHeight != theExpectedHeight ||
		  aHeaderIDLen != 0 || aColorMapType != 0 || anImageType != 2)))
	{
		p_fclose(aTGAFile);
		return nullptr;
	}

	Image* anImage = new Image();

	anImage->mWidth = anImageWidth;
	anImage->mHeight = anImageHeight;
	anImage->mBits = std::make_unique<uint32_t[]>(static_cast<size_t>(anImageWidth) * anImageHeight + 1);

	const int aPixelCount = anImageWidth * anImageHeight;
	if (p_fread(anImage->mBits.get(), 4, aPixelCount, aTGAFile) != static_cast<size_t>(aPixelCount))
	{
		p_fclose(aTGAFile);
		delete anImage;
		return nullptr;
	}

	// TGA stores BGRA in LE; on BE need to byteswap each pixel
	if constexpr (std::endian::native == std::endian::big)
	{
		uint32_t* ptr = anImage->mBits.get();
		for (int i = 0; i < anImageWidth * anImageHeight; i++, ptr++)
			*ptr = Sexy::ByteSwap32(*ptr);
	}

	p_fclose(aTGAFile);

	return anImage;
}

int ReadBlobBlock(PFILE* fp, uint8_t* data)
{
	uint8_t aCount = 0;
	if (p_fread(&aCount, sizeof(uint8_t), 1, fp) != 1)
		return 0;
	return static_cast<int>(p_fread(data, sizeof(uint8_t), aCount, fp));
}

static Image* GetGIFImage(PFILE* theFile, int theExpectedWidth, int theExpectedHeight)
{
	#define BitSet(byte,bit)  (((byte) & (bit)) == (bit))
	#define LSBFirstOrder(x,y)  (((y) << 8) | (x))

	int
		opacity;

	int i;

	uint8_t *p;

	uint8_t
		background,			// background color index in the global colormap
		c,
		flag,				// packed flag byte
		header[1664],
		magick[12];

	std::unique_ptr<uint8_t[]> global_colormap;

	unsigned int
		global_colors;

	/*
	Open image file.
	*/

	std::unique_ptr<PFILE, decltype(&p_fclose)> fp(theFile, &p_fclose);
	/*
	Determine if this is a GIF file.
	*/
	if (p_fread(magick, sizeof(uint8_t), 6, fp.get()) != 6)
		return nullptr;

	// a valid GIF file starts with a "GIF87" or "GIF89" signature
	if (((strncmp((char*)magick, "GIF87", 5) != 0) && (strncmp((char*)magick, "GIF89", 5) != 0)))
		return nullptr;

	global_colors = 0;

	uint16_t pw = 0;  // image width
	uint16_t ph = 0;  // image height

	// read the 7-byte logical screen descriptor
	p_fread(&pw, sizeof(short), 1, fp.get());
	p_fread(&ph, sizeof(short), 1, fp.get());
	pw = Sexy::FromLE16(pw);
	ph = Sexy::FromLE16(ph);
	p_fread(&flag, sizeof(uint8_t), 1, fp.get());
	p_fread(&background, sizeof(uint8_t), 1, fp.get());  // only meaningful when a global colormap exists
	p_fread(&c, sizeof(uint8_t), 1, fp.get());  // pixel aspect ratio

	if (BitSet(flag, 0x80))  // global colormap present
	{
		/*
		opacity global colormap.
		*/
		global_colors = 1 << ((flag & 0x07) + 1);  // lowest 3 bits give N; table size = 2^(N+1)
		global_colormap = std::make_unique<uint8_t[]>(3 * global_colors);  // 3 bytes per color, RGB

		p_fread(global_colormap.get(), sizeof(uint8_t), 3 * global_colors, fp.get());
	}

	opacity = (-1);

	for (; ; )
	{
		if (p_fread(&c, sizeof(uint8_t), 1, fp.get()) == 0)
			break;  // on read error or EOF, bail out and return nullptr

		if (c == ';')
			break;  /* terminator */
		if (c == '!')
		{
			/*
			GIF Extension block.
			*/
			p_fread(&c, sizeof(uint8_t), 1, fp.get());  // read the extension label

			switch (c)
			{
			case 0xf9:
			{
				/*
				Read Graphics Control extension.
				*/
				while (ReadBlobBlock(fp.get(), header) > 0);

				if ((header[0] & 0x01) == 1)
					opacity = header[3];
				break;
			}
			case 0xfe:
			{
				/*
				Read/Discard Comment extension.
				*/
				while (ReadBlobBlock(fp.get(), header) > 0);
				break;
			}
			case 0xff:
			{
				/*
				Read Netscape Loop extension.
				*/
				ReadBlobBlock(fp.get(), header);
				while (ReadBlobBlock(fp.get(), header) > 0);
				break;
			}
			default:
			{
				while (ReadBlobBlock(fp.get(), header) > 0);
				break;
			}
			}
		}

		if (c != ',')  // not an image descriptor
			continue;

		uint16_t pagex;
		uint16_t pagey;
		uint16_t width;
		uint16_t height;
		int colors;
		bool interlaced;

		p_fread(&pagex, sizeof(short), 1, fp.get());
		p_fread(&pagey, sizeof(short), 1, fp.get());
		p_fread(&width, sizeof(short), 1, fp.get());
		p_fread(&height, sizeof(short), 1, fp.get());
		pagex = Sexy::FromLE16(pagex);
		pagey = Sexy::FromLE16(pagey);
		width = Sexy::FromLE16(width);
		height = Sexy::FromLE16(height);
		p_fread(&flag, sizeof(uint8_t), 1, fp.get());

		colors = !BitSet(flag, 0x80) ? global_colors : 1 << ((flag & 0x07) + 1);  // use the local colormap if present, else the global one
		auto colortable = std::make_unique<uint32_t[]>(colors);

		interlaced = BitSet(flag, 0x40);

		if (width == 0 || height == 0 ||
			(theExpectedWidth > 0 && (width != theExpectedWidth || height != theExpectedHeight)))
			return nullptr;
		if (!BitSet(flag, 0x80))
		{
			/*
			Use global colormap.
			*/
			p = global_colormap.get();
			for (i = 0; i < (int)colors; i++)
			{
				int r = *p++;
				int g = *p++;
				int b = *p++;

				colortable[i] = 0xFF000000 | (r << 16) | (g << 8) | (b);
			}
		}
		else
		{
			/*
			Read local colormap.
			*/
			auto colormap = std::make_unique<uint8_t[]>(3 * colors);

			[[maybe_unused]] int pos = p_ftell(fp.get());

			p_fread(colormap.get(), sizeof(uint8_t), 3 * colors, fp.get());

			p = colormap.get();
			for (i = 0; i < (int)colors; i++)
			{
				int r = *p++;
				int g = *p++;
				int b = *p++;

				colortable[i] = 0xFF000000 | (r << 16) | (g << 8) | (b);
			}
		}

		global_colormap.reset();

constexpr const int MaxStackSize = 4096;
constexpr const int NullCode = -1;

		int
			available,
			bits,
			code,
			clear,
			code_mask,
			code_size,
			count,
			end_of_information,
			in_code,
			offset,
			old_code,
			pass,
			y;

		int
			x;

		unsigned int
			datum;

		std::unique_ptr<short[]> prefix;

		uint8_t
			data_size,
			first,
			* top_stack;

		std::unique_ptr<uint8_t[]>
			packet,
			pixel_stack,
			suffix;

		/*
		Allocate decoder tables.
		*/

		packet = std::make_unique<uint8_t[]>(256);
		prefix = std::make_unique<short[]>(MaxStackSize);
		suffix = std::make_unique<uint8_t[]>(MaxStackSize);
		pixel_stack = std::make_unique<uint8_t[]>(MaxStackSize + 1);

		/*
		Initialize GIF data stream decoder.
		*/
		if (p_fread(&data_size, sizeof(uint8_t), 1, fp.get()) != 1 || data_size < 2 || data_size > 8)
			return nullptr;
		clear = 1 << data_size;
		end_of_information = clear + 1;
		available = clear + 2;
		old_code = NullCode;
		code_size = data_size + 1;
		code_mask = (1 << code_size) - 1;
		for (code = 0; code < clear; code++)
		{
			prefix[code] = 0;
			suffix[code] = (uint8_t)code;
		}
		/*
		Decode GIF pixel stream.
		*/
		datum = 0;
		bits = 0;
		c = 0;
		count = 0;
		first = 0;
		offset = 0;
		pass = 0;
		top_stack = pixel_stack.get();

		auto aBits = std::make_unique_for_overwrite<uint32_t[]>(static_cast<size_t>(width) * height + 1);
		constexpr int aInterlaceStart[] = {0, 4, 2, 1};
		constexpr int aInterlaceStep[] = {8, 8, 4, 2};

		uint8_t* c = nullptr;

		for (y = 0; y < (int)height; y++)
		{
			uint32_t* q = aBits.get() + static_cast<size_t>(offset) * width;



			for (x = 0; x < (int)width; )
			{
				if (top_stack == pixel_stack.get())
				{
					if (bits < code_size)
					{
						/*
						Load bytes until there is enough bits for a code.
						*/
						if (count == 0)
						{
							/*
							Read a new data block.
							*/
							[[maybe_unused]] int pos = p_ftell(fp.get());

							count = ReadBlobBlock(fp.get(), packet.get());
							if (count <= 0)
								break;
							c = packet.get();
						}
						datum += (*c) << bits;
						bits += 8;
						c++;
						count--;
						continue;
					}
					/*
					Get the next code.
					*/
					code = datum & code_mask;
					datum >>= code_size;
					bits -= code_size;
					/*
					Interpret the code
					*/
					if ((code > available) || (code == end_of_information))
						break;
					if (code == clear)
					{
						/*
						Reset decoder.
						*/
						code_size = data_size + 1;
						code_mask = (1 << code_size) - 1;
						available = clear + 2;
						old_code = NullCode;
						continue;
					}
					if (old_code == NullCode)
					{
						if (code >= clear)
							return nullptr;
						*top_stack++ = suffix[code];
						old_code = code;
						first = (uint8_t)code;
						continue;
					}
					in_code = code;
					if (code >= available)
					{
						*top_stack++ = first;
						code = old_code;
					}
					while (code >= clear)
					{
						if (code >= available || top_stack >= pixel_stack.get() + MaxStackSize)
							return nullptr;
						*top_stack++ = suffix[code];
						code = prefix[code];
					}
					first = suffix[code];
					/*
					Add a new string to the string table,
					*/
					if (available >= MaxStackSize)
						break;
					*top_stack++ = first;
					prefix[available] = old_code;
					suffix[available] = first;
					available++;
					if (((available & code_mask) == 0) && (available < MaxStackSize))
					{
						code_size++;
						code_mask += available;
					}
					old_code = in_code;
				}
				/*
				Pop a pixel off the pixel stack.
				*/
				top_stack--;

				int index = (*top_stack);
				if (index >= colors)
					return nullptr;
				*q = colortable[index];

				if (index == opacity)
					*q = 0;

				x++;
				q++;
			}

			if (x < width)
				return nullptr;
			if (!interlaced)
				offset++;
			else
			{
				offset += aInterlaceStep[pass];
				while (offset >= height && pass < 3)
					offset = aInterlaceStart[++pass];
			}
		}

		Image* anImage = new Image();

		anImage->mWidth = width;
		anImage->mHeight = height;
		anImage->mBits = std::move(aBits);

		//TODO: Change for animation crap
		return anImage;
	}

	return nullptr;
}

typedef struct my_error_mgr * my_error_ptr;

struct my_error_mgr
{
  struct jpeg_error_mgr pub;	/* "public" fields */

  jmp_buf setjmp_buffer;	/* for return to caller */
};

METHODDEF(void)
my_error_exit (j_common_ptr cinfo)
{
  /* cinfo->err really points to a my_error_mgr struct, so coerce pointer */
  my_error_ptr myerr = (my_error_ptr) cinfo->err;

  /* Always display the message. */
  /* We could postpone this until after returning, if we chose. */
  (*cinfo->err->output_message) (cinfo);

  /* Return control to the setjmp point */
  longjmp(myerr->setjmp_buffer, 1);

}

bool ImageLib::WriteJPEGImage(const std::string& theFileName, Image* theImage)
{
	FILE *fp;

	if ((fp = Sexy::OpenDiskFile(Sexy::PathFromU8(theFileName), "wb")) == nullptr)
		return false;

	struct jpeg_compress_struct cinfo{};
	struct my_error_mgr jerr;

	cinfo.err = jpeg_std_error(&jerr.pub);
	jerr.pub.error_exit = my_error_exit;

	// must be volatile: assigned after setjmp, read in the error path after longjmp
	uint8_t* volatile aTempBuffer = nullptr;

	if (setjmp(jerr.setjmp_buffer))
	{
		/* If we get here, the JPEG code has signaled an error.
		 * We need to clean up the JPEG object, close the input file, and return.
		 */
		jpeg_destroy_compress(&cinfo);
		delete[] (uint8_t*)aTempBuffer;
		fclose(fp);
		return false;
	}

	jpeg_create_compress(&cinfo);

	cinfo.image_width = theImage->mWidth;
	cinfo.image_height = theImage->mHeight;
	cinfo.input_components = 3;
	cinfo.in_color_space = JCS_RGB;
	cinfo.optimize_coding = TRUE;
	jpeg_set_defaults(&cinfo);
	jpeg_set_quality(&cinfo, 80, TRUE);

	jpeg_stdio_dest(&cinfo, fp);

	jpeg_start_compress(&cinfo, TRUE);

	int row_stride = theImage->GetWidth() * 3;

	aTempBuffer = new uint8_t[row_stride];

	uint32_t* aSrcPtr = theImage->mBits.get();

	for (int aRow = 0; aRow < theImage->mHeight; aRow++)
	{
		uint8_t* aDest = aTempBuffer;

		for (int aCol = 0; aCol < theImage->mWidth; aCol++)
		{
			uint32_t src = *(aSrcPtr++);

			*aDest++ = (src >> 16) & 0xFF;
			*aDest++ = (src >>  8) & 0xFF;
			*aDest++ = (src      ) & 0xFF;
		}

		uint8_t* aRowBuffer = aTempBuffer;
		jpeg_write_scanlines(&cinfo, &aRowBuffer, 1);
	}

	delete [] aTempBuffer;
	aTempBuffer = nullptr; // jpeg_finish_compress may still longjmp; avoid double delete in the error path

	jpeg_finish_compress(&cinfo);
	jpeg_destroy_compress(&cinfo);

	fclose(fp);

	return true;
}

bool ImageLib::WritePNGImage(const std::string& theFileName, Image* theImage)
{
	png_structp png_ptr;
	png_infop info_ptr;

	FILE *fp;

	if ((fp = Sexy::OpenDiskFile(Sexy::PathFromU8(theFileName), "wb")) == nullptr)
		return false;

	png_ptr = png_create_write_struct(PNG_LIBPNG_VER_STRING,
	  nullptr, nullptr, nullptr);

	if (png_ptr == nullptr)
	{
		fclose(fp);
		return false;
	}

	// Allocate/initialize the memory for image information.  REQUIRED.
	info_ptr = png_create_info_struct(png_ptr);
	if (info_ptr == nullptr)
	{
		fclose(fp);
		png_destroy_write_struct(&png_ptr, (png_infopp)nullptr);
		return false;
	}

   // Set error handling if you are using the setjmp/longjmp method (this is
   // the normal method of doing things with libpng).  REQUIRED unless you
   // set up your own error handlers in the png_create_write_struct() earlier.

	if (setjmp(png_jmpbuf(png_ptr)))
	{
		// Free all of the memory associated with the png_ptr and info_ptr
		png_destroy_write_struct(&png_ptr, &info_ptr);
		fclose(fp);
		// If we get here, we had a problem writeing the file
		return false;
	}

	png_init_io(png_ptr, fp);

	png_color_8 sig_bit;
	sig_bit.red = 8;
	sig_bit.green = 8;
	sig_bit.blue = 8;
	/* if the image has an alpha channel then */
	sig_bit.alpha = 8;
	png_set_sBIT(png_ptr, info_ptr, &sig_bit);
	png_set_bgr(png_ptr);

	png_set_IHDR(png_ptr, info_ptr, theImage->mWidth, theImage->mHeight, 8, PNG_COLOR_TYPE_RGB_ALPHA,
	   PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_BASE, PNG_FILTER_TYPE_BASE);

	png_write_info(png_ptr, info_ptr);

	for (int i = 0; i < theImage->mHeight; i++)
	{
		png_bytep aRowPtr = (png_bytep) (theImage->mBits.get() + i*theImage->mWidth);
		png_write_rows(png_ptr, &aRowPtr, 1);
	}

	// write rest of file, and get additional chunks in info_ptr - REQUIRED
	png_write_end(png_ptr, info_ptr);

	// clean up after the write, and free any memory allocated - REQUIRED
	png_destroy_write_struct(&png_ptr, &info_ptr);

	// close the file
	fclose(fp);

	return true;
}

bool ImageLib::WriteTGAImage(const std::string& theFileName, Image* theImage)
{
	FILE* aTGAFile = Sexy::OpenDiskFile(Sexy::PathFromU8(theFileName), "wb");
	if (aTGAFile == nullptr)
		return false;

	uint8_t aHeaderIDLen = 0;
	fwrite(&aHeaderIDLen, sizeof(uint8_t), 1, aTGAFile);

	uint8_t aColorMapType = 0;
	fwrite(&aColorMapType, sizeof(uint8_t), 1, aTGAFile);

	uint8_t anImageType = 2;
	fwrite(&anImageType, sizeof(uint8_t), 1, aTGAFile);

	uint16_t aFirstEntryIdx = 0;
	aFirstEntryIdx = Sexy::ToLE16(aFirstEntryIdx);
	fwrite(&aFirstEntryIdx, sizeof(uint16_t), 1, aTGAFile);

	uint16_t aColorMapLen = 0;
	aColorMapLen = Sexy::ToLE16(aColorMapLen);
	fwrite(&aColorMapLen, sizeof(uint16_t), 1, aTGAFile);

	uint8_t aColorMapEntrySize = 0;
	fwrite(&aColorMapEntrySize, sizeof(uint8_t), 1, aTGAFile);

	uint16_t anXOrigin = 0;
	anXOrigin = Sexy::ToLE16(anXOrigin);
	fwrite(&anXOrigin, sizeof(uint16_t), 1, aTGAFile);

	uint16_t aYOrigin = 0;
	aYOrigin = Sexy::ToLE16(aYOrigin);
	fwrite(&aYOrigin, sizeof(uint16_t), 1, aTGAFile);

	uint16_t anImageWidth = theImage->mWidth;
	anImageWidth = Sexy::ToLE16(anImageWidth);
	fwrite(&anImageWidth, sizeof(uint16_t), 1, aTGAFile);

	uint16_t anImageHeight = theImage->mHeight;
	anImageHeight = Sexy::ToLE16(anImageHeight);
	fwrite(&anImageHeight, sizeof(uint16_t), 1, aTGAFile);

	uint8_t aBitCount = 32;
	fwrite(&aBitCount, sizeof(uint8_t), 1, aTGAFile);

	uint8_t anImageDescriptor = 8 | (1<<5);
	fwrite(&anImageDescriptor, sizeof(uint8_t), 1, aTGAFile);

	if constexpr (std::endian::native == std::endian::little)
	{
		fwrite(theImage->mBits.get(), 4, theImage->mWidth * theImage->mHeight, aTGAFile);
	}
	else
	{
		std::vector<uint32_t> aPixelsLE(theImage->mBits.get(), theImage->mBits.get() + theImage->mWidth * theImage->mHeight);
		for (uint32_t& pixel : aPixelsLE)
			pixel = Sexy::ToLE32(pixel);
		fwrite(aPixelsLE.data(), 4, aPixelsLE.size(), aTGAFile);
	}

	fclose(aTGAFile);

	return true;
}

// JPEG Pak Reader

typedef struct {
	struct jpeg_source_mgr pub;	/* public fields */

	PFILE * infile;		/* source stream */
	JOCTET * buffer;		/* start of buffer */
	boolean start_of_file;	/* have we gotten any data yet? */
} pak_source_mgr;

typedef pak_source_mgr * pak_src_ptr;

constexpr const int INPUT_BUF_SIZE = 4096;

METHODDEF(void) init_source (j_decompress_ptr cinfo)
{
	pak_src_ptr src = (pak_src_ptr) cinfo->src;
	src->start_of_file = TRUE;
}

METHODDEF(boolean) fill_input_buffer (j_decompress_ptr cinfo)
{
	pak_src_ptr src = (pak_src_ptr) cinfo->src;
	size_t nbytes;

	nbytes = p_fread(src->buffer, 1, INPUT_BUF_SIZE, src->infile);

	if (nbytes <= 0) {
		if (src->start_of_file)	/* Treat empty input file as fatal error */
			ERREXIT(cinfo, JERR_INPUT_EMPTY);
		WARNMS(cinfo, JWRN_JPEG_EOF);
		/* Insert a fake EOI marker */
		src->buffer[0] = (JOCTET) 0xFF;
		src->buffer[1] = (JOCTET) JPEG_EOI;
		nbytes = 2;
	}

	src->pub.next_input_byte = src->buffer;
	src->pub.bytes_in_buffer = nbytes;
	src->start_of_file = FALSE;

	return TRUE;
}

METHODDEF(void) skip_input_data (j_decompress_ptr cinfo, long num_bytes)
{
	pak_src_ptr src = (pak_src_ptr) cinfo->src;

	if (num_bytes > 0) {
		while (num_bytes > (long) src->pub.bytes_in_buffer) {
			num_bytes -= (long) src->pub.bytes_in_buffer;
			(void) fill_input_buffer(cinfo);
		}
		src->pub.next_input_byte += (size_t) num_bytes;
		src->pub.bytes_in_buffer -= (size_t) num_bytes;
	}
}

METHODDEF(void) term_source (j_decompress_ptr /* cinfo */)
{
	/* no work necessary here */
}

void jpeg_pak_src (j_decompress_ptr cinfo, PFILE* infile)
{
	pak_src_ptr src;

	/* The source object and input buffer are made permanent so that a series
	* of JPEG images can be read from the same file by calling jpeg_stdio_src
	* only before the first one.  (If we discarded the buffer at the end of
	* one image, we'd likely lose the start of the next one.)
	* This makes it unsafe to use this manager and a different source
	* manager serially with the same JPEG object.  Caveat programmer.
	*/
	if (cinfo->src == nullptr) {	/* first time for this JPEG object? */
		cinfo->src = (struct jpeg_source_mgr *)
			(*cinfo->mem->alloc_small) ((j_common_ptr) cinfo, JPOOL_PERMANENT,
			sizeof(pak_source_mgr));
		src = (pak_src_ptr) cinfo->src;
		src->buffer = (JOCTET *)
			(*cinfo->mem->alloc_small) ((j_common_ptr) cinfo, JPOOL_PERMANENT,
			INPUT_BUF_SIZE * sizeof(JOCTET));
	}

	src = (pak_src_ptr) cinfo->src;
	src->pub.init_source = init_source;
	src->pub.fill_input_buffer = fill_input_buffer;
	src->pub.skip_input_data = skip_input_data;
	src->pub.resync_to_restart = jpeg_resync_to_restart; /* use default method */
	src->pub.term_source = term_source;
	src->infile = infile;
	src->pub.bytes_in_buffer = 0; /* forces fill_input_buffer on first read */
	src->pub.next_input_byte = nullptr; /* until buffer loaded */
}


static Image* GetJPEGImage(PFILE* fp, int theExpectedWidth, int theExpectedHeight)
{

	struct jpeg_decompress_struct cinfo{};
	struct my_error_mgr jerr;

	cinfo.err = jpeg_std_error(&jerr.pub);
	jerr.pub.error_exit = my_error_exit;

	// must be volatile: assigned after setjmp, read in the error path after longjmp
	uint32_t* volatile aBits = nullptr;
	Image* volatile anImage = nullptr;

	if (setjmp(jerr.setjmp_buffer))
	{
		/* If we get here, the JPEG code has signaled an error.
		 * We need to clean up the JPEG object, close the input file, and return.
		 */
		jpeg_destroy_decompress(&cinfo);
		delete[] (uint32_t*)aBits;
		delete anImage;
		p_fclose(fp);
		return 0;
	}

	jpeg_create_decompress(&cinfo);
	jpeg_pak_src(&cinfo, fp);
	jpeg_read_header(&cinfo, TRUE);
	if (theExpectedWidth > 0 &&
		(cinfo.image_width != static_cast<unsigned>(theExpectedWidth) ||
		 cinfo.image_height != static_cast<unsigned>(theExpectedHeight)))
	{
		jpeg_destroy_decompress(&cinfo);
		p_fclose(fp);
		return nullptr;
	}
	jpeg_start_decompress(&cinfo);
	int row_stride = cinfo.output_width * cinfo.output_components;

	uint8_t** buffer = (*cinfo.mem->alloc_sarray)
		((j_common_ptr) &cinfo, JPOOL_IMAGE, row_stride, 1);

	aBits = new uint32_t[static_cast<size_t>(cinfo.output_width) * cinfo.output_height + 1];
	uint32_t* q = aBits;

	if (cinfo.output_components==1)
	{
		while (cinfo.output_scanline < cinfo.output_height)
		{
			jpeg_read_scanlines(&cinfo, buffer, 1);

			uint8_t* p = *buffer;
			for (unsigned int i = 0; i < cinfo.output_width; i++)
			{
				int r = *p++;
				*q++ = 0xFF000000 | (r << 16) | (r << 8) | (r);
			}
		}
	}
	else
	{
		while (cinfo.output_scanline < cinfo.output_height)
		{
			jpeg_read_scanlines(&cinfo, buffer, 1);

			uint8_t* p = *buffer;
			for (unsigned int i = 0; i < cinfo.output_width; i++)
			{
				int r = *p++;
				int g = *p++;
				int b = *p++;

				*q++ = 0xFF000000 | (r << 16) | (g << 8) | (b);
			}
		}
	}

	anImage = new Image();
	anImage->mWidth = cinfo.output_width;
	anImage->mHeight = cinfo.output_height;
	anImage->mBits.reset(aBits);
	aBits = nullptr; // anImage owns it now; avoid double delete in the error path

	jpeg_finish_decompress(&cinfo);
	jpeg_destroy_decompress(&cinfo);

	p_fclose(fp);

	return anImage;
}

bool ImageLib::gAutoLoadAlpha = true;
bool ImageLib::gIgnoreJPEG2000Alpha = true;

using ImageLoader = Image* (*)(PFILE*, int, int);
using ImageExtEntry = std::pair<std::string_view, ImageLoader>;
static constexpr std::array<ImageExtEntry, 4> kImageExts = {
	ImageExtEntry{ ".png"sv, GetPNGImage },
	ImageExtEntry{ ".jpg"sv, GetJPEGImage },
	ImageExtEntry{ ".gif"sv, GetGIFImage },
	ImageExtEntry{ ".tga"sv, GetTGAImage },
};

static bool EqualsIgnoreCase(std::string_view theLeft, std::string_view theRight)
{
	if (theLeft.size() != theRight.size())
		return false;

	for (size_t i = 0; i < theLeft.size(); i++)
	{
		const uint8_t aLeftChar = static_cast<uint8_t>(theLeft[i]);
		const uint8_t aRightChar = static_cast<uint8_t>(theRight[i]);
		if (std::tolower(aLeftChar) != std::tolower(aRightChar))
			return false;
	}

	return true;
}

static bool CheckSinglePath(std::string_view thePath)
{
	if (thePath.empty())
		return false;

	if (gPakInterface && gPakInterface->Contains(thePath))
		return true;

	return Sexy::ResourceFileExists(thePath);
}

static bool FastFileExists(std::string_view thePath)
{
	if (thePath.empty())
		return false;

	const auto aFilePath = Sexy::PathFromU8(thePath);
	if (aFilePath.has_extension())
		return CheckSinglePath(thePath);

	std::string aCandidate(thePath);
	const auto aBaseLen = aCandidate.size();
	for (const auto& [aExt, _] : kImageExts)
	{
		aCandidate.resize(aBaseLen);
		aCandidate.append(aExt);
		if (CheckSinglePath(aCandidate))
			return true;
	}

	return false;
}

static Image* TryLoadByExt(const std::string& theBaseName, std::string_view theExt)
{
	for (const auto& [aKnownExt, aLoader] : kImageExts)
	{
		if (theExt.empty() || EqualsIgnoreCase(theExt, aKnownExt))
		{
			const auto aPath = theBaseName + std::string(aKnownExt);
			if (PFILE* aFile = p_fopen(aPath.c_str(), "rb"))
			{
				if (Image* anImage = aLoader(aFile, 0, 0))
				{
					anImage->mTextureSource.mRgbPath = PakInterface::NormalizePakPath(aPath);
					return anImage;
				}
			}
		}
	}
	return nullptr;
}

static void ComposeAlpha(Image* theImage, Image* theAlphaImage)
{
	if (theImage->mWidth != theAlphaImage->mWidth ||
		theImage->mHeight != theAlphaImage->mHeight)
		return;

	uint32_t* aDstBits = theImage->mBits.get();
	const uint32_t* aSrcBits = theAlphaImage->mBits.get();
	const int aSize = theImage->mWidth * theImage->mHeight;

	for (int i = 0; i < aSize; i++)
		aDstBits[i] = (aDstBits[i] & 0x00FFFFFF) | ((aSrcBits[i] & 0xFF) << 24);
}

static void ApplyAlphaAsImage(Image* theImage, uint32_t theBaseColor)
{
	uint32_t* aBits = theImage->mBits.get();
	const int aSize = theImage->mWidth * theImage->mHeight;

	for (int i = 0; i < aSize; i++)
		aBits[i] = theBaseColor | ((aBits[i] & 0xFF) << 24);
}

Image* ImageLib::GetImage(const std::string& theFilename, bool lookForAlphaImage, uint32_t theAlphaComposeColor)
{
	if (!gAutoLoadAlpha)
		lookForAlphaImage = false;

	const auto aLastSlashPos = theFilename.rfind('/');
	const auto aLastDotPos = theFilename.rfind('.');

	std::string_view anExt;
	std::string aFilename;

	if (aLastDotPos != std::string::npos &&
		(aLastSlashPos == std::string::npos || aLastDotPos > aLastSlashPos))
	{
		anExt = std::string_view(theFilename).substr(aLastDotPos);
		aFilename = theFilename.substr(0, aLastDotPos);
	}
	else
		aFilename = theFilename;

	// Load image, trying each supported format
	Image* anImage = TryLoadByExt(aFilename, anExt);

	// Probe alpha images with fast existence check
	std::unique_ptr<Image> anAlphaImage;
	if (lookForAlphaImage)
	{
		const auto slashEnd = (aLastSlashPos != std::string::npos) ? aLastSlashPos + 1 : 0;
		const std::string alphaPath1 = theFilename.substr(0, slashEnd) + "_" +
			theFilename.substr(slashEnd);

		if (FastFileExists(alphaPath1))
			anAlphaImage.reset(GetImage(alphaPath1, false));

		if (!anAlphaImage)
		{
			const std::string alphaPath2 = theFilename + "_";
			if (FastFileExists(alphaPath2))
				anAlphaImage.reset(GetImage(alphaPath2, false));
		}
	}

	// Compose alpha channel with image
	if (anAlphaImage)
	{
		if (anImage)
		{
			if (anImage->mWidth == anAlphaImage->mWidth && anImage->mHeight == anAlphaImage->mHeight)
				anImage->mTextureSource.mAlphaPath = anAlphaImage->mTextureSource.mRgbPath;
			ComposeAlpha(anImage, anAlphaImage.get());
		}
		else
		{
			anImage = anAlphaImage.release();
			anImage->mTextureSource.mAlphaPath = std::move(anImage->mTextureSource.mRgbPath);
			anImage->mTextureSource.mRgbPath.clear();
			anImage->mTextureSource.mAlphaColor = theAlphaComposeColor;
			ApplyAlphaAsImage(anImage, theAlphaComposeColor);
		}
	}

	return anImage;
}


namespace
{
using FilePtr = std::unique_ptr<FILE, decltype(&fclose)>;

struct HdEntry
{
	long mOffset;
	uint32_t mSize;
};

using HdPakIndex = std::unordered_map<std::string, HdEntry, Sexy::CaseInsensitiveHash, Sexy::CaseInsensitiveEqual>;
using HdDirectoryIndex = std::unordered_map<std::string, std::filesystem::path, Sexy::CaseInsensitiveHash, Sexy::CaseInsensitiveEqual>;

FilePtr gHdPakFile(nullptr, &fclose);
std::mutex gHdPakMutex;
std::mutex gMapFingerprintMutex;
std::unordered_map<std::string, uint64_t> gMapFingerprints;
HdPakIndex gHdPakIndex, gExtIndex, gExtZombiesIndex, gExtMapsIndex;
FilePtr gExtFile(nullptr, &fclose);
FilePtr gExtZombiesFile(nullptr, &fclose);
FilePtr gExtMapsFile(nullptr, &fclose);
std::unordered_map<std::string, std::unique_ptr<Sexy::MemoryImage>> gExtImages;
HdDirectoryIndex gHdDirectoryIndex;

bool ReadPakBytes(FILE* theFile, void* theData, size_t theSize)
{
	if (fread(theData, 1, theSize, theFile) != theSize)
		return false;
	for (auto& aByte : std::span{static_cast<uint8_t*>(theData), theSize})
		aByte ^= 0xF7;
	return true;
}

bool IndexHdPak(const std::filesystem::path& thePak, FilePtr& file, HdPakIndex& index)
{
	FilePtr aFile(Sexy::OpenDiskFile(thePak, "rb"), &fclose);
	if (!aFile || fseek(aFile.get(), 0, SEEK_END) != 0)
		return false;
	const long aSize = ftell(aFile.get());
	if (aSize < 9 || aSize > INT_MAX || fseek(aFile.get(), 0, SEEK_SET) != 0)
	{
		Sexy::LogErrorLn("[HD] invalid pak size: {}", Sexy::PathToU8(thePak));
		return false;
	}

	uint32_t aHeader[2]{};
	if (!ReadPakBytes(aFile.get(), aHeader, sizeof(aHeader)) ||
		Sexy::FromLE32(aHeader[0]) != 0xBAC04AC0 || aHeader[1] != 0)
	{
		Sexy::LogErrorLn("[HD] invalid pak header: {}", Sexy::PathToU8(thePak));
		return false;
	}

	HdPakIndex anIndex;
	long aPayloadSize = 0;
	for (;;)
	{
		uint8_t aFlags, aNameSize;
		if (!ReadPakBytes(aFile.get(), &aFlags, 1))
		{
			Sexy::LogErrorLn("[HD] truncated pak index: {}", Sexy::PathToU8(thePak));
			return false;
		}
		if (aFlags & 0x80)
			break;
		char aName[255];
		uint32_t anEntrySize;
		uint64_t aTimestamp;
		if (!ReadPakBytes(aFile.get(), &aNameSize, 1) || aNameSize == 0 ||
			!ReadPakBytes(aFile.get(), aName, aNameSize) ||
			!ReadPakBytes(aFile.get(), &anEntrySize, sizeof(anEntrySize)) ||
			!ReadPakBytes(aFile.get(), &aTimestamp, sizeof(aTimestamp)))
		{
			Sexy::LogErrorLn("[HD] malformed pak entry: {}", Sexy::PathToU8(thePak));
			return false;
		}
		anEntrySize = Sexy::FromLE32(anEntrySize);
		if (anEntrySize > static_cast<unsigned long>(aSize - aPayloadSize) || anIndex.size() >= 65536)
		{
			Sexy::LogErrorLn("[HD] invalid pak entry size: {}", Sexy::PathToU8(thePak));
			return false;
		}
		const auto aPath = Sexy::CanonicalizePath(std::string_view(aName, aNameSize));
		if ((&index == &gExtIndex && !aPath.starts_with("ext_plants/")) ||
			(&index == &gExtZombiesIndex && !aPath.starts_with("ext_zombies/")) ||
			(&index == &gExtMapsIndex && !aPath.starts_with("ext_maps/")) ||
			!Sexy::IsCanonicalRelativePath(aPath) || aPath.find('\0') != std::string::npos ||
			!anIndex.try_emplace(aPath, HdEntry{aPayloadSize, anEntrySize}).second)
		{
			Sexy::LogErrorLn("[HD] rejected pak entry '{}' in {}", aPath, Sexy::PathToU8(thePak));
			return false;
		}
		aPayloadSize += anEntrySize;
	}

	const long anIndexEnd = ftell(aFile.get());
	if (anIndex.empty() || anIndexEnd < 0 || aPayloadSize != aSize - anIndexEnd)
	{
		Sexy::LogErrorLn("[HD] pak payload size mismatch: {}", Sexy::PathToU8(thePak));
		return false;
	}
	for (auto& [aPath, anEntry] : anIndex)
		anEntry.mOffset += anIndexEnd;
	file = std::move(aFile);
	index = std::move(anIndex);
	Sexy::LogInfoLn("[HD] override pak found: {}, indexed {} files", Sexy::PathToU8(thePak), index.size());
	return true;
}

void IndexHdDirectory(const std::filesystem::path& theDir, std::string_view thePrefix = {})
{
	namespace fs = std::filesystem;
	std::error_code anError;
	if (!fs::is_directory(theDir, anError))
		return;
	const auto aPreviousCount = gHdDirectoryIndex.size();
	for (fs::recursive_directory_iterator anItem(theDir, fs::directory_options::skip_permission_denied, anError), anEnd;
		!anError && anItem != anEnd; anItem.increment(anError))
	{
		std::error_code aStatusError;
		const std::string anExt = Sexy::PathToU8(anItem->path().extension());
		if (anItem->is_regular_file(aStatusError) && std::ranges::any_of(kImageExts,
			[&anExt](const auto& theFormat) { return EqualsIgnoreCase(anExt, theFormat.first); }))
		{
			const auto aRelativePath = anItem->path().lexically_relative(theDir);
			gHdDirectoryIndex.try_emplace(
				Sexy::CanonicalizePath(std::string(thePrefix) + Sexy::PathToU8(aRelativePath)), anItem->path());
		}
	}
	Sexy::LogInfoLn("[HD] override dir found: {}, indexed {} files", Sexy::PathToU8(theDir),
		gHdDirectoryIndex.size() - aPreviousCount);
}

std::unique_ptr<Image> DecodeHdEntry(const std::filesystem::path& theFileName, const HdEntry* theEntry,
	std::string_view theExt, int theWidth, int theHeight, FILE* archive = nullptr)
{
	const auto aLoader = std::ranges::find_if(kImageExts,
		[theExt](const ImageExtEntry& theItem) { return EqualsIgnoreCase(theExt, theItem.first); });
	if (aLoader == kImageExts.end())
		return nullptr;
	constexpr long aMaxEntryBytes = 64 * 1024 * 1024;
	std::vector<uint8_t> aBytes;
	if (theEntry)
	{
		if (theEntry->mSize == 0 || theEntry->mSize > aMaxEntryBytes)
			return nullptr;
		aBytes.resize(theEntry->mSize);
		// Keep the startup archive open even when Android replaces its directory entry.
		std::scoped_lock aLock(gHdPakMutex);
		if (fseek(archive, theEntry->mOffset, SEEK_SET) != 0 ||
			!ReadPakBytes(archive, aBytes.data(), aBytes.size()))
			return nullptr;
	}
	else
	{
		FilePtr aFile(Sexy::OpenDiskFile(theFileName, "rb"), &fclose);
		if (!aFile || fseek(aFile.get(), 0, SEEK_END) != 0)
			return nullptr;
		const long aSize = ftell(aFile.get());
		if (aSize <= 0 || aSize > aMaxEntryBytes || fseek(aFile.get(), 0, SEEK_SET) != 0)
			return nullptr;
		aBytes.resize(static_cast<size_t>(aSize));
		if (fread(aBytes.data(), 1, aBytes.size(), aFile.get()) != aBytes.size())
			return nullptr;
	}

	auto* aStream = new PFILE{};
	aStream->mEntryBytes = aBytes;
	std::unique_ptr<Image> anImage(aLoader->second(aStream, theWidth, theHeight));
	if (!anImage || anImage->mWidth != theWidth || anImage->mHeight != theHeight)
		return nullptr;
	return anImage;
}

bool HasHdEntry(const std::string& thePath)
{
	return !thePath.empty() && (gExtIndex.contains(thePath) || gExtZombiesIndex.contains(thePath) || gExtMapsIndex.contains(thePath) || gHdPakIndex.contains(thePath) || gHdDirectoryIndex.contains(thePath));
}

std::unique_ptr<Image> DecodeHdImage(const std::string& thePath, int theWidth, int theHeight, bool theUsePak)
{
	const auto aDot = thePath.rfind('.');
	if (aDot == std::string::npos)
		return nullptr;
	const std::string_view anExt = std::string_view(thePath).substr(aDot);
	if (theUsePak)
	{
		if (const auto entry = gExtIndex.find(thePath); entry != gExtIndex.end())
		{
			auto image = DecodeHdEntry({}, &entry->second, anExt, theWidth, theHeight, gExtFile.get());
			if (!image) Sexy::LogErrorLn("[ext_plants] Texture decode failed: {}", thePath);
			return image;
		}
		if (const auto entry = gExtZombiesIndex.find(thePath); entry != gExtZombiesIndex.end())
		{
			auto image = DecodeHdEntry({}, &entry->second, anExt, theWidth, theHeight, gExtZombiesFile.get());
			if (!image) Sexy::LogErrorLn("[ext_zombies] Texture decode failed: {}", thePath);
			return image;
		}
		if (const auto entry = gExtMapsIndex.find(thePath); entry != gExtMapsIndex.end())
		{
			auto image = DecodeHdEntry({}, &entry->second, anExt, theWidth, theHeight, gExtMapsFile.get());
			if (!image) Sexy::LogErrorLn("[ext_maps] Texture decode failed: {}", thePath);
			return image;
		}
		if (const auto anEntry = gHdPakIndex.find(thePath); anEntry != gHdPakIndex.end())
			return DecodeHdEntry({}, &anEntry->second, anExt, theWidth, theHeight, gHdPakFile.get());
	}
	else if (const auto anEntry = gHdDirectoryIndex.find(thePath); anEntry != gHdDirectoryIndex.end())
		return DecodeHdEntry(anEntry->second, nullptr, anExt, theWidth, theHeight);
	return nullptr;
}

uint64_t ComputePakFingerprint(FILE* file, const HdPakIndex& index, const std::string& prefix)
{
	if (!file) return 0;
	// Hash the decoded files in stable order, independent of pack offsets and timestamps.
	std::vector<std::string> paths;
	for (const auto& [path, entry] : index)
		if (path.starts_with(prefix)) paths.push_back(path);
	if (paths.empty()) return 0;
	std::sort(paths.begin(), paths.end());
	uint64_t hash = 14695981039346656037ULL;
	auto add = [&](unsigned char byte) { hash = (hash ^ byte) * 1099511628211ULL; };
	std::scoped_lock lock(gHdPakMutex);
	unsigned char buffer[16384];
	for (const auto& path : paths)
	{
		const auto& entry = index.at(path);
		for (unsigned char byte : path) add(byte);
		add(0);
		for (int shift = 0; shift < 32; shift += 8) add(static_cast<unsigned char>(entry.mSize >> shift));
		if (fseek(file, entry.mOffset, SEEK_SET)) return 0;
		for (size_t left = entry.mSize; left; )
		{
			const size_t count = std::min(left, sizeof(buffer));
			if (!ReadPakBytes(file, buffer, count)) return 0;
			for (size_t i = 0; i < count; ++i) add(buffer[i]);
			left -= count;
		}
	}
	return hash ? hash : 1;
}

std::string ReadExtMapBytes(const std::string& path, size_t prefix = 0, size_t maxBytes = 16 * 1024 * 1024)
{
	if (!path.starts_with("ext_maps/") || !gExtMapsFile) return {};
	const auto it = gExtMapsIndex.find(path);
	if (it == gExtMapsIndex.end()) return {};
	const auto& entry = it->second;
	if (entry.mSize > maxBytes || prefix > entry.mSize) return {};
	std::string bytes(prefix ? prefix : entry.mSize, 0);
	std::scoped_lock lock(gHdPakMutex);
	if (fseek(gExtMapsFile.get(), entry.mOffset, SEEK_SET) || !ReadPakBytes(gExtMapsFile.get(), bytes.data(), bytes.size()))
		return {};
	return bytes;
}

std::string ReadExtZombieBytes(const std::string& path, size_t prefix = 0, size_t maxBytes = 16 * 1024 * 1024)
{
	if (!path.starts_with("ext_zombies/") || !gExtZombiesFile) return {};
	const auto it = gExtZombiesIndex.find(path);
	if (it == gExtZombiesIndex.end()) return {};
	const auto& entry = it->second;
	if (entry.mSize > maxBytes || prefix > entry.mSize) return {};
	std::string bytes(prefix ? prefix : entry.mSize, 0);
	std::scoped_lock lock(gHdPakMutex);
	if (fseek(gExtZombiesFile.get(), entry.mOffset, SEEK_SET) || !ReadPakBytes(gExtZombiesFile.get(), bytes.data(), bytes.size()))
		return {};
	return bytes;
}
}

uint64_t ImageLib::ExtensionFingerprint(const std::string& prefix)
{
	if (prefix.starts_with("ext_maps/"))
		return ExtMapFingerprint(prefix);
	if (prefix.starts_with("ext_zombies/"))
		return ComputePakFingerprint(gExtZombiesFile.get(), gExtZombiesIndex, prefix);
	return ComputePakFingerprint(gExtFile.get(), gExtIndex, prefix);
}

bool ImageLib::HasExtension(const std::string& path)
{
	if (path.starts_with("ext_zombies/"))
		return gExtZombiesIndex.contains(path);
	return path.starts_with("ext_plants/") && gExtIndex.contains(path);
}

std::string ImageLib::ReadExtension(const std::string& path, size_t prefix, size_t maxBytes)
{
	if (path.starts_with("ext_maps/")) return ReadExtMapBytes(path, prefix, maxBytes);
	if (path.starts_with("ext_zombies/")) return ReadExtZombieBytes(path, prefix, maxBytes);
	if (!HasExtension(path)) return {};
	const auto& entry = gExtIndex.at(path);
	if (entry.mSize > maxBytes || prefix > entry.mSize) return {};
	std::string bytes(prefix ? prefix : entry.mSize, 0);
	std::scoped_lock lock(gHdPakMutex);
	if (fseek(gExtFile.get(), entry.mOffset, SEEK_SET) || !ReadPakBytes(gExtFile.get(), bytes.data(), bytes.size()))
		return {};
	return bytes;
}

Sexy::MemoryImage* ImageLib::ExtensionImage(const std::string& path)
{
	// Keep only a logical image descriptor. GL reads the 2x payload on upload.
	if (auto it = gExtImages.find(path); it != gExtImages.end()) return it->second.get();
	if (path.starts_with("ext_maps/"))
	{
		auto image = LoadExtMapSprite(path);
		if (!image) return nullptr;
		return (gExtImages[path] = std::move(image)).get();
	}
	const bool aZombie = path.starts_with("ext_zombies/");
	const char* aTag = aZombie ? "[ext_zombies]" : "[ext_plants]";
	const auto header = ReadExtension(path, 24);
	if (header.size() != 24 || header.substr(1, 3) != "PNG")
	{
		Sexy::LogErrorLn("{} Missing or invalid PNG: {}", aTag, path);
		return nullptr;
	}
	auto dimension = [&](int n) {
		auto p = reinterpret_cast<const unsigned char*>(header.data() + n);
		return p[0] || p[1] ? 0 : p[2] * 256 + p[3];
	};
	const int w = dimension(16), h = dimension(20);
	if (!w || !h || w > 4096 || h > 4096 || (w | h) & 1)
	{
		Sexy::LogErrorLn("{} Invalid 2x dimensions for {}: {}x{}", aTag, path, w, h);
		return nullptr;
	}
	auto image = std::make_unique<Sexy::MemoryImage>();
	image->mWidth = w / 2;
	image->mHeight = h / 2;
	image->mHasAlpha = image->mHasTrans = true;
	image->mTextureSource.mRgbPath = path;
	return (gExtImages[path] = std::move(image)).get();
}

void ImageLib::ClearExtensionImages(bool mapsOnly)
{
	// Live plant definitions still own references during a map pack refresh.
	if (mapsOnly)
		std::erase_if(gExtImages, [](const auto& entry) { return entry.first.starts_with("ext_maps/"); });
	else
		gExtImages.clear();
}

bool ImageLib::HasExtMapAsset(const std::string& path)
{
	if (!path.starts_with("ext_maps/") || !gExtMapsFile)
		return false;
	if (path.ends_with('/'))
	{
		return gExtMapsIndex.contains(path + "bg_slice_0.png") &&
			gExtMapsIndex.contains(path + "bg_slice_1.png") &&
			gExtMapsIndex.contains(path + "bg_slice_2.png");
	}
	return gExtMapsIndex.contains(path);
}

uint64_t ImageLib::ExtMapFingerprint(const std::string& prefix)
{
	// The index is immutable until InitHdOverrides. Never scan the entire
	// pack per frame while rendering a missing or broken extension.
	std::scoped_lock lock(gMapFingerprintMutex);
	if (auto it = gMapFingerprints.find(prefix); it != gMapFingerprints.end()) return it->second;
	const auto fingerprint = ComputePakFingerprint(gExtMapsFile.get(), gExtMapsIndex, prefix);
	if (fingerprint) gMapFingerprints.emplace(prefix, fingerprint);
	return fingerprint;
}

std::unique_ptr<Sexy::MemoryImage> ImageLib::LoadExtMapSlice(const std::string& path, bool hasAlpha)
{
	if (!Sexy::gSexyAppBase || !Sexy::gSexyAppBase->mGLInterface ||
		!path.starts_with("ext_maps/") || !gExtMapsFile || !gExtMapsIndex.contains(path))
		return nullptr;

	const auto header = ReadExtMapBytes(path, 24);
	if (header.size() != 24 || header.substr(1, 3) != "PNG")
	{
		Sexy::LogErrorLn("[ext_maps] Missing or invalid PNG: {}", path);
		return nullptr;
	}
	auto dimension = [&](int n) {
		auto p = reinterpret_cast<const unsigned char*>(header.data() + n);
		return p[0] || p[1] ? 0 : p[2] * 256 + p[3];
	};
	const int w = dimension(16), h = dimension(20);
	if (!w || !h || w > 4096 || h > 4096 || ((w | h) & 1))
	{
		Sexy::LogErrorLn("[ext_maps] Invalid 2x dimensions for {}: {}x{}", path, w, h);
		return nullptr;
	}

	auto image = std::make_unique<Sexy::MemoryImage>();
	image->mWidth = w / 2;
	image->mHeight = h / 2;
	image->mHasAlpha = hasAlpha;
	image->mHasTrans = hasAlpha;
	image->mPurgeBits = true;
	image->mTextureSource.mRgbPath = path;

	if (!Sexy::gSexyAppBase->mGLInterface->CreateImageTexture(image.get()))
	{
		Sexy::LogErrorLn("[ext_maps] Failed to upload ext_maps texture: {}", path);
		return nullptr;
	}
	return image;
}

std::unique_ptr<Sexy::MemoryImage> ImageLib::LoadExtMapSprite(const std::string& path)
{
	return LoadExtMapSlice(path, true);
}

std::vector<std::filesystem::path> ImageLib::ExtensionPakSearchOrder(
	const std::vector<std::filesystem::path>& theRoots,
	const std::string& thePakName,
	bool thePreferBundled)
{
	std::vector<std::filesystem::path> aCandidates;
	const auto aAddCandidate = [&aCandidates](const std::filesystem::path& theCandidate)
	{
		if (theCandidate.empty() ||
			std::find(aCandidates.begin(), aCandidates.end(), theCandidate) != aCandidates.end())
			return;
		aCandidates.push_back(theCandidate);
	};
	if (thePreferBundled && !theRoots.empty() && !theRoots.front().empty())
		aAddCandidate(theRoots.front() / "bundled" / thePakName);
	for (size_t i = 0; i < theRoots.size(); ++i)
	{
		const auto& aRoot = theRoots[i];
		if (aRoot.empty() || std::find(theRoots.begin(), theRoots.begin() + i, aRoot) != theRoots.begin() + i)
			continue;
		aAddCandidate(aRoot / thePakName);
	}
	return aCandidates;
}

bool ImageLib::InitHdOverrides(bool theEnabled)
{
	EgyptSandstormSystem::BeforeMapReload();
	ClearExtensionImages();
	gHdPakFile.reset();
	gHdPakIndex.clear();
	gHdDirectoryIndex.clear();
	gExtIndex.clear();
	gExtFile.reset();
	gExtZombiesIndex.clear();
	gExtZombiesFile.reset();
	std::scoped_lock fingerprintLock(gMapFingerprintMutex);
	gMapFingerprints.clear();
	gExtMapsIndex.clear();
	gExtMapsFile.reset();
#ifdef _WIN32
	// A local executable can ship a newer incremental pack than its language directory.
	if (const auto* base = SDL_GetBasePath())
	{
		const auto baseDir = Sexy::PathFromU8(base);
		IndexHdPak(baseDir / "ext_plants.pak", gExtFile, gExtIndex);
		IndexHdPak(baseDir / "ext_zombies.pak", gExtZombiesFile, gExtZombiesIndex);
		IndexHdPak(baseDir / "ext_maps.pak", gExtMapsFile, gExtMapsIndex);
	}
#endif

	std::vector<std::filesystem::path> aRoots{Sexy::PathFromU8(Sexy::GetResourceFolder())};
#if defined(__ANDROID__) && !defined(__TERMUX__)
	if (const char* anExternal = SDL_GetAndroidExternalStoragePath())
		aRoots.push_back(Sexy::PathFromU8(anExternal));
	if (const char* anInternal = SDL_GetAndroidInternalStoragePath())
		aRoots.push_back(Sexy::PathFromU8(anInternal));
#endif
	for (auto& aRoot : aRoots)
	{
		std::error_code anError;
		aRoot = std::filesystem::weakly_canonical(aRoot.empty() ? "." : aRoot, anError);
	}
#if defined(__ANDROID__) && !defined(__TERMUX__)
	constexpr bool aPreferBundledExtensions = true;
#else
	constexpr bool aPreferBundledExtensions = false;
#endif
	const auto aIndexExtensionPak = [&](const std::string& thePakName, FilePtr& theFile, HdPakIndex& theIndex)
	{
		if (theFile)
			return;
		for (const auto& aCandidate : ExtensionPakSearchOrder(aRoots, thePakName, aPreferBundledExtensions))
		{
			if (IndexHdPak(aCandidate, theFile, theIndex))
				return;
		}
	};
	aIndexExtensionPak("ext_plants.pak", gExtFile, gExtIndex);
	aIndexExtensionPak("ext_zombies.pak", gExtZombiesFile, gExtZombiesIndex);
	aIndexExtensionPak("ext_maps.pak", gExtMapsFile, gExtMapsIndex);
	for (size_t i = 0; i < aRoots.size(); ++i)
	{
		const auto& aRoot = aRoots[i];
		if (aRoot.empty() || std::find(aRoots.begin(), aRoots.begin() + i, aRoot) != aRoots.begin() + i)
			continue;
		if (!theEnabled) continue;
		if (!gHdPakFile)
			IndexHdPak(aRoot / "hd.pak", gHdPakFile, gHdPakIndex);
		IndexHdDirectory(aRoot / "hd_override");
	}
	if (!gExtMapsFile)
	{
		std::error_code ec;
		const auto cwd = std::filesystem::current_path(ec);
		if (!ec && !cwd.empty())
			IndexHdPak(cwd / "ext_maps.pak", gExtMapsFile, gExtMapsIndex);
	}
	if (!gExtZombiesFile)
	{
		std::error_code ec;
		const auto cwd = std::filesystem::current_path(ec);
		if (!ec && !cwd.empty())
			IndexHdPak(cwd / "ext_zombies.pak", gExtZombiesFile, gExtZombiesIndex);
	}
	if (!gExtFile)
		Sexy::LogInfoLn("[ext_plants] ext_plants.pak not found in resource/base roots");
	if (!gExtZombiesFile)
		Sexy::LogInfoLn("[ext_zombies] ext_zombies.pak not found in resource/base roots");
	if (!gExtMapsFile)
		Sexy::LogInfoLn("[ext_maps] ext_maps.pak not found in resource/base roots");
	if (!theEnabled) return false;
	// The generated Chinese font sheets are fallback assets, not an external HD pack.
	const bool aHasHdPack = gHdPakFile || !gHdDirectoryIndex.empty();
	for (size_t i = 0; i < aRoots.size(); ++i)
	{
		const auto& aRoot = aRoots[i];
		if (!aRoot.empty() && std::find(aRoots.begin(), aRoots.begin() + i, aRoot) == aRoots.begin() + i)
			IndexHdDirectory(aRoot / "data" / "hd-fonts", "data/");
	}
	return aHasHdPack;
}

bool ImageLib::HasHdOverride(const TextureSource& theSource)
{
	return (theSource.mRgbPath.empty() ? HasHdEntry(theSource.mAlphaPath) : HasHdEntry(theSource.mRgbPath)) &&
		(theSource.mAlphaPath.empty() || HasHdEntry(theSource.mAlphaPath));
}

std::unique_ptr<Image> ImageLib::LoadHdOverride(const TextureSource& theSource, int theWidth, int theHeight)
{
	constexpr int aMaxPhysicalPixels = 16 * 1024 * 1024;
	if (!HasHdOverride(theSource) || theWidth <= 0 || theHeight <= 0 ||
		static_cast<int64_t>(theWidth) * theHeight > aMaxPhysicalPixels / 4)
		return nullptr;
	const int aWidth = theWidth * 2;
	const int aHeight = theHeight * 2;

	// RGB and mask must be a complete pair from the same source.
	for (bool usePak : {true, false})
	{
		std::unique_ptr<Image> anImage, anAlpha;
		if (!theSource.mRgbPath.empty())
		{
			anImage = DecodeHdImage(theSource.mRgbPath, aWidth, aHeight, usePak);
			if (!anImage)
				continue;
		}
		if (!theSource.mAlphaPath.empty())
		{
			const int anAlphaWidth = (theWidth / theSource.mAlphaCols) * 2;
			const int anAlphaHeight = (theHeight / theSource.mAlphaRows) * 2;
			anAlpha = DecodeHdImage(theSource.mAlphaPath, anAlphaWidth, anAlphaHeight, usePak);
			if (!anAlpha)
				continue;
			if (!anImage)
			{
				ApplyAlphaAsImage(anAlpha.get(), theSource.mAlphaColor);
				return anAlpha;
			}
			if (theSource.mAlphaCols == 1 && theSource.mAlphaRows == 1)
				ComposeAlpha(anImage.get(), anAlpha.get());
			else
			{
				for (int y = 0; y < anAlphaHeight * theSource.mAlphaRows; ++y)
					for (int x = 0; x < anAlphaWidth * theSource.mAlphaCols; ++x)
					{
						auto& aPixel = anImage->mBits[y * aWidth + x];
						const uint32_t anOpacity = anAlpha->mBits[(y % anAlphaHeight) * anAlphaWidth + x % anAlphaWidth];
						aPixel = (aPixel & 0x00FFFFFF) | ((anOpacity & 0xFF) << 24);
					}
			}
		}
		if (theSource.mPixelFilter)
			for (int i = 0; i < aWidth * aHeight; ++i)
				anImage->mBits[i] = theSource.mPixelFilter(anImage->mBits[i]);
		if (theSource.mRegionPixelFilter)
			for (int y = 0; y < aHeight; ++y)
				for (int x = 0; x < aWidth; ++x)
					anImage->mBits[y * aWidth + x] = theSource.mRegionPixelFilter(
						anImage->mBits[y * aWidth + x], x, y, aWidth, aHeight);
		return anImage;
	}
	return nullptr;
}
