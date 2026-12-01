/*
 * MiniIOSurface: a stand-in for Apple's closed IOSurface.kext, enough of it for the Darwin
 * window server and its clients to share pixel buffers on a machine without Apple hardware.
 *
 * The protocol (user client selectors, traps and the layout of the structures the kernel
 * hands to IOSurface.framework) was worked out from the user-space side of Darwin userland 16.5, and redone for iOS 27.2.1 (24B156).
 */
#ifndef _IOKIT_MINIIOSURFACE_H
#define _IOKIT_MINIIOSURFACE_H

#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOBufferMemoryDescriptor.h>

#include "MiniDrivers.h"

#define MINISURF_MAX_PLANES     4
#define MINISURF_RESULT_MAX     0xc68           /* what IOSurface.framework reserves for a result: 0x88 + 20 planes */

/*
 * The layouts are iOS 27.2.1's (24B156), read from IOSurface.framework's accessors (IOSurfaceClientGet*, the client
 * object keeps the result at +0x70, the planes at +0xf8), 11-21. iOS 16's (0xa68: a 0x68 header, 0x80-byte planes,
 * 32-bit sizes) is gone: this kernel serves iOS 27 only.
 */

/* One plane, as IOSurface.framework reads it (0x98 bytes). */
struct minisurf_plane {
	uint64_t width;                         /* 0x00 */
	uint64_t height;                        /* 0x08 */
	uint64_t reserved10;
	uint64_t offset;                        /* 0x18 from the base address */
	uint64_t bytesPerRow;                   /* 0x20 */
	uint64_t size;                          /* 0x28 */
	uint16_t bytesPerElement;               /* 0x30 */
	uint8_t  elementWidth;                  /* 0x32 */
	uint8_t  elementHeight;                 /* 0x33 */
	uint8_t  componentCount;                /* 0x34 */
	uint8_t  addressFormat;                 /* 0x35 */
	uint8_t  reserved36[2];
	uint8_t  componentBitDepth[4];          /* 0x38 */
	uint8_t  componentBitOffset[4];         /* 0x3c */
	uint8_t  componentName[4];              /* 0x40 */
	uint8_t  componentType[4];              /* 0x44 */
	uint8_t  componentRange[4];             /* 0x48 */
	uint8_t  reserved4c[0x20];
	uint8_t  compression;                   /* 0x6c: 1 = compressed, then there is no base address */
	uint8_t  reserved6d[0x1b];
	uint32_t extendedPixels[4];             /* 0x88 */
};

/* What "create" and the lookups return: this header, then the planes (at least one). */
struct minisurf_result {
	uint64_t base;                          /* 0x00 where the memory is mapped in the client */
	uint64_t shared;                        /* 0x08 struct minisurf_shared, mapped in the client */
	uint64_t aux;                           /* 0x10 struct minisurf_aux, mapped in the client */
	uint32_t sid;                           /* 0x18 */
	uint32_t reserved1c;
	uint64_t allocSize;                     /* 0x20 */
	uint64_t width;                         /* 0x28 */
	uint64_t height;                        /* 0x30 */
	uint64_t bytesPerRow;                   /* 0x38 */
	uint64_t offset;                        /* 0x40 of the pixels from the base address */
	uint32_t pixelFormat;                   /* 0x48 */
	uint32_t reserved4c;
	uint64_t reserved50;
	uint32_t planeCount;                    /* 0x58 */
	uint32_t reserved5c;
	uint16_t bytesPerElement;               /* 0x60 */
	uint8_t  elementWidth;                  /* 0x62 */
	uint8_t  elementHeight;                 /* 0x63 */
	uint32_t cacheMode;                     /* 0x64 */
	uint32_t lockSeed;                      /* 0x68 the client keeps the seed of its last lock here */
	uint8_t  subsampling;                   /* 0x6c */
	uint8_t  prohibitUseCount;              /* 0x6d */
	uint16_t reserved6e;
	uint32_t parentID;                      /* 0x70 */
	uint32_t sliceCount;                    /* 0x74 */
	uint64_t traceID;                       /* 0x78 */
	uint64_t protectionOptions;             /* 0x80 */
};

#define MINISURF_ATTACHMENTS_SIZE       0x84    /* IOSurfaceClientGetBulkAttachments' limit */
#define MINISURF_ATTACHMENT_YCBCR       0x3a    /* the YCbCr matrix byte (IOSurfaceClientGetYCbCrMatrix: shared +0x6e) */

/* State that every client reads straight from memory shared with the kernel. */
struct minisurf_shared {
	uint64_t registryID;                    /* 0x00 */
	uint16_t accelID;                       /* 0x08 */
	uint16_t accelSubID;                    /* 0x0a */
	uint32_t seed;                          /* 0x0c changes when somebody has written the pixels */
	uint32_t reserved10;
	uint8_t  tiled;                         /* 0x14 */
	uint8_t  reserved15[3];
	uint64_t useCount;                      /* 0x18 two 32-bit counters, one per category */
	uint32_t valuesSeed;                    /* 0x20 */
	uint32_t wiringAssertionCount;          /* 0x24 */
	uint32_t valuesSize;                    /* 0x28 room needed to fetch the values; 0 = none */
	uint8_t  pixelSizeCasting;              /* 0x2c */
	uint8_t  displayable;                   /* 0x2d */
	uint8_t  sysMemOnly;                    /* 0x2e */
	uint8_t  dataPropertyFlags;             /* 0x2f */
	uint8_t  memoryRegionUsed[4];           /* 0x30 */
	uint8_t  attachments[MINISURF_ATTACHMENTS_SIZE];     /* 0x34 the "bulk attachments" */
	uint64_t compressedMemoryUsed[5];       /* 0xb8 */
};

struct minisurf_aux {
	uint64_t timestamps[5];                 /* IOSurfaceClientGetIndexedTimestamp: 0..4 */
	uint64_t detachModeCode;                /* 0x28 */
};

#define MINISURF_AUX_OFFSET     0x400           /* of the aux structure inside the shared page */

class MiniIOSurface : public OSObject
{
	OSDeclareDefaultStructors(MiniIOSurface);

public:
	uint32_t                        sid;
	uint32_t                        holders;        /* clients, send rights, kernel users */
	IOBufferMemoryDescriptor *      memory;         /* one page of shared state, then the pixels */
	uint8_t *                       kbase;          /* the same, in the kernel */
	/*
	 * ... unless the surface was made around memory its maker has already (IOSurfaceAddress):
	 * then the pixels are that memory, held in place and seen from the kernel as well, and
	 * `memory` is the page of shared state alone.
	 */
	IOMemoryDescriptor *            client;
	IOMemoryMap *                   clientMap;
	task_t                          clientTask;     /* whose memory it is (not held: only compared) */
	mach_vm_address_t               clientAddress;  /* ... and where it is there */
	uint8_t *                       kpixels;        /* where the pixel memory starts in the kernel, either way */
	uint32_t                        cleanSeed;      /* (12-01) the seed its pixels were last written back to memory at (MiniIOSurfaceCleanForGPU) */
	uint32_t                        displayUse;     /* (12-01) the display's own uses alone (MiniIOSurfaceDisplayUse): on the panel, or may still be read */
	uint32_t                        gpuImageOffset; /* (12-01) > 0: the GPU's RGBA8 image of a two-plane 4:4:4 surface, from the pixels' start */
	int                             scanoutSlot;    /* > 0: its pixels are a scan-out slot's (MiniIOMobileFramebuffer, fb_zc=1) */
	uint32_t                        drawn;          /* the GPU's last submission that names the pixels (0: none) */
	struct minisurf_result          info;           /* addresses not filled in */
	struct minisurf_plane           planes[MINISURF_MAX_PLANES];
	OSDictionary *                  values;
	uint32_t                        useCount[2];
	uint32_t                        purgeable;
	bool                            traced;         /* made by a program of boot-arg surftrace_of: its ports are said too */
	/* (11-27) Apple's IOSurface state the user client keeps besides (IOSurface.kext, the macOS KDK's, decompiled) */
	struct {
		class IOSurfaceSharedEvent *    event;          /* held */
		uint64_t                        value;          /* done once the event's value is at least this */
		bool                            write;
	} transactions[32];                             /* append_transaction / query / prune */
	uint32_t                        transactionCount;
	void *                          dataProperty[6];        /* set_data_property: index 0-5, up to 1024 bytes each */
	uint32_t                        dataPropertySize[6];
	bool                            tiled;
	uint32_t                        tileFormat;

	virtual bool
	init(void) APPLE_KEXT_OVERRIDE
	{
		return OSObject::init();
	}
	virtual void free(void) APPLE_KEXT_OVERRIDE;

	struct minisurf_shared *
	shared(void) const
	{
		return (struct minisurf_shared *) kbase;
	}
	struct minisurf_aux *
	aux(void) const
	{
		return (struct minisurf_aux *) (kbase + MINISURF_AUX_OFFSET);
	}
	/* The first byte of the pixels (the "base address" clients see). */
	uint8_t *
	pixels(void) const
	{
		return kpixels + info.offset;
	}
	void updateValuesState(void);
};

/*
 * For other parts of the kernel (the framebuffer).
 * A surface found or made here is held until MiniIOSurfaceDrop().
 */
MiniIOSurface * MiniIOSurfaceCopy(uint32_t sid);
/*
 * What making and freeing surfaces has cost since this was last asked: how many, microseconds
 * each; how many got memory that was kept from one before.
 */
void            MiniIOSurfaceCost(uint32_t * made, uint64_t * making, uint32_t * freed, uint64_t * freeing, uint32_t * again);
/* Clear the memory that is kept of surfaces that are gone, for the next ones: when the caller has a moment. */
void            MiniIOSurfaceClearKept(void);
/* Wait, for so many milliseconds at most, until the GPU is done with a surface's pixels (hakios.akita_gpu.cpp). */
bool            MiniIOSurfaceDrawn(MiniIOSurface * surface, uint64_t milliseconds);
MiniIOSurface * MiniIOSurfaceCreateSimple(uint32_t width, uint32_t height, uint32_t pixelFormat);
void            MiniIOSurfaceDrop(MiniIOSurface * surface);
/*
 * The display's own use of a surface (+1 while the panel shows it or may still read it, -1 after): it is part of the
 * use count that IOSurfaceIsInUse reads, as a display driver keeps it on an iPhone, so that CoreAnimation draws the
 * next frame into another surface (11-10: without it frames were drawn into the one being scanned out: torn frames).
 */
void            MiniIOSurfaceDisplayUse(MiniIOSurface * surface, int delta);
/*
 * (12-01) The surface's pixels written back from the processors' caches to memory, if a client has written them since
 * the last time (the seed): the GPU does not see the caches, and sampled a surface the processor had just drawn --
 * a layer's backing store, an icon redrawn -- with what memory held before in places (thin lines for a frame).
 * Returns the bytes cleaned (0: nothing new).
 */
uint32_t        MiniIOSurfaceCleanForGPU(MiniIOSurface * surface);
/* (12-01) is the surface of that id on the panel (or may the panel still read it)? */
bool            MiniIOSurfaceOnDisplay(uint32_t sid);
/* A Mach send right for the surface in the task (what IOSurfaceCreateMachPort gives); 0 on failure. */
mach_port_name_t MiniIOSurfaceMakeSendRight(task_t task, MiniIOSurface * surface);


#endif /* _IOKIT_MINIIOSURFACE_H */
