/*
 *  Building models of IFC (ISO 16739) as binary glTF files. Only this file sees
 *  both the decoder and the rest: no GPAC here, no C++ outside.
 *
 *  This file is part of the Bevara filters, LGPL-2.1-or-later.
 */
#ifndef IFC_DECODE_H
#define IFC_DECODE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
	unsigned char *glb;       /* to be freed by ifc_free() */
	size_t size;
	size_t products;          /* walls, doors, beams... that have a shape */
	size_t failed;            /* those whose shape could not be made */
	size_t triangles;
	char schema[32];          /* IFC2X3, IFC4, IFC4X3... */
	char message[160];        /* why it failed */
} IfcModel;

#define IFC_OK          0
#define IFC_ERR_MEMORY -1
#define IFC_ERR_DATA   -2
#define IFC_ERR_EMPTY  -3

/* Is this a STEP file (ISO 10303-21) with a schema of IFC? */
int ifc_probe(const unsigned char *data, size_t size);

int ifc_decode(const unsigned char *data, size_t size, IfcModel *out);
void ifc_free(IfcModel *m);

#ifdef __cplusplus
}
#endif
#endif
