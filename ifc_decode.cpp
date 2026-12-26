/*
 *  Building models of IFC (ISO 16739) as binary glTF files, by web-ifc: every
 *  product that has a shape, with its openings cut out, in its colour. Openings
 *  and spaces, which are volumes of air, are left out.
 *
 *  This file is part of the Bevara filters, LGPL-2.1-or-later.
 */

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <new>
#include <string>
#include <tuple>
#include <vector>

#include <spdlog/spdlog.h>

#include "web-ifc/geometry/IfcGeometryProcessor.h"
#include "web-ifc/parsing/IfcLoader.h"
#include "web-ifc/schema/IfcSchemaManager.h"

#include "ifc_decode.h"

namespace
{
/* how a circle is cut, and what the shapes of one file may come to */
constexpr uint16_t CIRCLE = 24;
constexpr size_t MOST_TRIANGLES = 20000000;

/* the triangles of one colour */
struct Part
{
	std::vector<float> points, normals;
	std::vector<uint32_t> index;
	float low[3] = {INFINITY, INFINITY, INFINITY}, high[3] = {-INFINITY, -INFINITY, -INFINITY};
};

using Colour = std::tuple<int, int, int, int>;

int to_byte(double v) { return v > 0 ? v < 1 ? (int)std::lround(v * 255) : 255 : 0; }

double to_linear(int c)
{
	const double v = c / 255.0;
	return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}

bool finite(const glm::dvec3 &v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

/* What web-ifc cannot place is left out, triangle by triangle: a shape that is
 * wrong in one corner is still worth seeing. */
size_t add(Part &part, const webifc::geometry::IfcGeometry &g, const glm::dmat4 &m)
{
	const size_t stride = bimGeometry::VERTEX_FORMAT_SIZE_FLOATS, n = g.vertexData.size() / stride;
	const size_t first = part.points.size() / 3;
	const bool mirrored = glm::determinant(glm::dmat3(m)) < 0;
	const glm::dmat3 turn = glm::transpose(glm::inverse(glm::dmat3(m)));
	std::vector<char> good(n);
	size_t added = 0;

	if (first + n > 0xFFFFFFFEu)
		return 0;
	for (size_t i = 0; i < n; i++)
	{
		const double *v = &g.vertexData[i * stride];
		const glm::dvec3 p = glm::dvec3(m * glm::dvec4(v[0], v[1], v[2], 1));
		glm::dvec3 d = turn * glm::dvec3(v[3], v[4], v[5]);
		const double length = glm::length(d);
		good[i] = finite(p) && glm::length(p) < 1e30;
		d = length > 0 && std::isfinite(length) ? d / length : glm::dvec3(0, 1, 0);
		for (int k = 0; k < 3; k++)
		{
			part.points.push_back(good[i] ? (float)p[k] : 0);
			part.normals.push_back((float)d[k]);
		}
	}
	for (size_t i = 0; i + 2 < g.indexData.size(); i += 3)
	{
		uint32_t a = g.indexData[i], b = g.indexData[i + 1], c = g.indexData[i + 2];
		if (a >= n || b >= n || c >= n || !good[a] || !good[b] || !good[c])
			continue;
		if (mirrored)
			std::swap(b, c);
		for (uint32_t t : {a, b, c})
		{
			part.index.push_back((uint32_t)(first + t));
			for (int k = 0; k < 3; k++)
			{
				const float v = part.points[(first + t) * 3 + k];
				part.low[k] = std::min(part.low[k], v);
				part.high[k] = std::max(part.high[k], v);
			}
		}
		added++;
	}
	return added;
}

void put32(unsigned char *to, uint32_t v)
{
	for (int i = 0; i < 4; i++)
		to[i] = (unsigned char)(v >> 8 * i);
}

int write_glb(const std::map<Colour, Part> &parts, IfcModel *out)
{
	std::string meshes, materials, accessors, views;
	char text[512];
	size_t at = 0, n = 0;

	for (const auto &[colour, p] : parts)
	{
		const auto &[r, g, b, a] = colour;
		if (p.index.empty())
			continue;
		const char *comma = n ? "," : "";
		const size_t points = p.points.size() * 4, index = p.index.size() * 4;
		snprintf(text, sizeof(text), "%s{\"attributes\":{\"POSITION\":%zu,\"NORMAL\":%zu},\"indices\":%zu,\"material\":%zu}", comma, n * 3, n * 3 + 1, n * 3 + 2, n);
		meshes += text;
		snprintf(text, sizeof(text), "%s{\"pbrMetallicRoughness\":{\"baseColorFactor\":[%.6f,%.6f,%.6f,%.6f],\"metallicFactor\":0,\"roughnessFactor\":0.9},\"doubleSided\":true%s}", comma,
			to_linear(r), to_linear(g), to_linear(b), a / 255.0, a < 255 ? ",\"alphaMode\":\"BLEND\"" : "");
		materials += text;
		snprintf(text, sizeof(text), "%s{\"bufferView\":%zu,\"componentType\":5126,\"count\":%zu,\"type\":\"VEC3\",\"min\":[%.9g,%.9g,%.9g],\"max\":[%.9g,%.9g,%.9g]},", comma,
			n * 3, p.points.size() / 3, p.low[0], p.low[1], p.low[2], p.high[0], p.high[1], p.high[2]);
		accessors += text;
		snprintf(text, sizeof(text), "{\"bufferView\":%zu,\"componentType\":5126,\"count\":%zu,\"type\":\"VEC3\"},{\"bufferView\":%zu,\"componentType\":5125,\"count\":%zu,\"type\":\"SCALAR\"}",
			n * 3 + 1, p.normals.size() / 3, n * 3 + 2, p.index.size());
		accessors += text;
		snprintf(text, sizeof(text), "%s{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu,\"target\":34962},{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu,\"target\":34962},{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu,\"target\":34963}", comma,
			at, points, at + points, points, at + 2 * points, index);
		views += text;
		at += 2 * points + index;
		n++;
	}
	if (!n)
		return IFC_ERR_EMPTY;
	std::string json = "{\"asset\":{\"version\":\"2.0\",\"generator\":\"Bevara webifc\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0}],\"meshes\":[{\"primitives\":["
		+ meshes + "]}],\"materials\":[" + materials + "],\"accessors\":[" + accessors + "],\"bufferViews\":[" + views + "],\"buffers\":[{\"byteLength\":" + std::to_string(at) + "}]}";
	json.resize((json.size() + 3) & ~(size_t)3, ' ');
	const uint64_t size = (uint64_t)28 + json.size() + at;
	if (size > 0xFFFFFFF0u)
		return IFC_ERR_MEMORY;
	unsigned char *to = (unsigned char *)malloc((size_t)size);
	if (!to)
		return IFC_ERR_MEMORY;
	out->glb = to;
	out->size = (size_t)size;
	memcpy(to, "glTF", 4);
	put32(to + 4, 2);
	put32(to + 8, (uint32_t)size);
	put32(to + 12, (uint32_t)json.size());
	memcpy(to + 16, "JSON", 4);
	memcpy(to + 20, json.data(), json.size());
	to += 20 + json.size();
	put32(to, (uint32_t)at);
	memcpy(to + 4, "BIN\0", 4);
	to += 8;
	for (const auto &[colour, p] : parts)
	{
		if (p.index.empty())
			continue;
		for (const auto *v : {&p.points, &p.normals})
		{
			memcpy(to, v->data(), v->size() * 4);
			to += v->size() * 4;
		}
		memcpy(to, p.index.data(), p.index.size() * 4);
		to += p.index.size() * 4;
	}
	return IFC_OK;
}

int decode(const unsigned char *data, size_t size, IfcModel *out)
{
	using namespace webifc;
	/* one line per shape that it does not like: the count is given instead */
	spdlog::set_level(spdlog::level::off);

	static const schema::IfcSchemaManager schemas;
	/* the file is read in pieces of this many bytes, all of them kept */
	const size_t piece = std::min<size_t>(std::max<size_t>(size, 1 << 16), 16 << 20);
	parsing::IfcLoader loader((uint32_t)piece, 0, 10000, schemas);
	const bool loaded = loader.LoadFile([&](char *to, size_t from, size_t n) -> uint32_t {
		n = from < size ? std::min(n, size - from) : 0;
		memcpy(to, data + (n ? from : 0), n);
		return (uint32_t)n;
	});
	if (!loaded)
	{
		snprintf(out->message, sizeof(out->message), "This is not a STEP file that can be read");
		return IFC_ERR_DATA;
	}
	geometry::IfcGeometryProcessor shapes(loader, schemas, CIRCLE, true, 1e-4, 1e-4, 1e-4, 1e-10, 1e-4, 1, 150);
	std::map<Colour, Part> parts;

	for (const auto type : schemas.GetIfcElementList())
	{
		if (type == schema::IFCOPENINGELEMENT || type == schema::IFCOPENINGSTANDARDCASE || type == schema::IFCSPACE)
			continue;
		for (const uint32_t id : loader.GetExpressIDsWithType(type))
		{
			size_t made = 0;
			try
			{
				const geometry::IfcFlatMesh mesh = shapes.GetFlatMesh(id);
				for (const auto &placed : mesh.geometries)
				{
					const glm::dvec4 c = placed.hasColor ? placed.color : glm::dvec4(0.8, 0.8, 0.8, 1);
					made += add(parts[{to_byte(c.x), to_byte(c.y), to_byte(c.z), to_byte(c.w)}], shapes.GetGeometry(placed.geometryExpressID), placed.transformation);
				}
			}
			catch (const std::bad_alloc &)
			{
				throw;
			}
			catch (...)
			{
				out->failed++;
			}
			out->products += made > 0;
			out->triangles += made;
			shapes.Clear(true);
			if (out->triangles > MOST_TRIANGLES)
			{
				snprintf(out->message, sizeof(out->message), "The model has more than %zu million triangles", MOST_TRIANGLES / 1000000);
				return IFC_ERR_MEMORY;
			}
		}
	}
	return write_glb(parts, out);
}

/* the word of the schema: FILE_SCHEMA(('IFC4')) */
const char *find_schema(const unsigned char *data, size_t size, size_t *length)
{
	const char *s = (const char *)data, *end = s + std::min<size_t>(size, 1 << 16);
	static const char key[] = "FILE_SCHEMA";
	const char *p = std::search(s, end, key, key + sizeof(key) - 1);
	p = std::find(p, end, '\'');
	if (end - p < 5 || memcmp(p + 1, "IFC", 3))
		return nullptr;
	*length = (size_t)(std::find(p + 1, end, '\'') - p - 1);
	return p + 1;
}
}

extern "C" int ifc_probe(const unsigned char *data, size_t size)
{
	size_t n;
	static const char key[] = "ISO-10303-21;";
	const size_t head = std::min<size_t>(size, 256);
	return std::search(data, data + head, key, key + sizeof(key) - 1) != data + head && find_schema(data, size, &n);
}

extern "C" int ifc_decode(const unsigned char *data, size_t size, IfcModel *out)
{
	size_t n = 0;
	memset(out, 0, sizeof(*out));
	if (!ifc_probe(data, size))
	{
		snprintf(out->message, sizeof(out->message), "This is not an IFC file");
		return IFC_ERR_DATA;
	}
	const char *schema = find_schema(data, size, &n);
	snprintf(out->schema, sizeof(out->schema), "%.*s", (int)std::min<size_t>(n, sizeof(out->schema) - 1), schema);
	try
	{
		return decode(data, size, out);
	}
	catch (const std::bad_alloc &)
	{
		return IFC_ERR_MEMORY;
	}
	catch (const std::exception &e)
	{
		snprintf(out->message, sizeof(out->message), "%s", e.what());
	}
	catch (...)
	{
	}
	return IFC_ERR_DATA;
}

extern "C" void ifc_free(IfcModel *m)
{
	free(m->glb);
	m->glb = nullptr;
}
