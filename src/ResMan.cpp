#include "ResMan.h"

#include "Log.h"
#include "Settings.h"
//#include "Log.h"

//#include "boost/filesystem/fstream.hpp"    // ditto

#include <eastwood/PakFile.h>

#include <boost/filesystem/path.hpp>
#include <boost/filesystem/operations.hpp>

#include <assert.h>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <iostream>

namespace bfs = boost::filesystem;

// ------------------------------------------------------------------

Resource::Resource(bfs::path path, bool writable) : m_path(path), mb_writable(writable)
{
}

Resource::~Resource()
{

}

std::string Resource::getRealPath(std::string path)
{
    bfs::path fullpath(m_path);
    fullpath /= path;
    return fullpath.string();
}

// ------------------------------------------------------------------

DIRResource::DIRResource(bfs::path path, bool writable) : Resource(path, writable)
{
}

eastwood::IStream& DIRResource::getFile(std::string path)
{
    const auto filePath = getRealPath(path);
    mb_file.close();
    mb_file.clear();
    mb_file.open(filePath, std::ios::binary);
    if (!mb_file)
        throw std::runtime_error("Could not open resource " + filePath);

    m_stream = mb_file;
    return m_stream;
}

std::string DIRResource::readText(std::string path)
{
    const auto filePath = getRealPath(path);
    std::ifstream file(filePath);
    if (!file)
        throw std::runtime_error("Could not open resource " + filePath);

    std::ostringstream contents;
    contents << file.rdbuf();
    if (file.bad())
        throw std::runtime_error("Could not read resource " + filePath);

    return contents.str();
}

bool DIRResource::exists(std::string path)
{
    return bfs::is_regular_file(getRealPath(path));
}

// ------------------------------------------------------------------

WritableDIRResource::WritableDIRResource(std::string path, bool writable) : DIRResource(path, writable)
{
    if (writable)
        bfs::create_directories(m_path);
}

void WritableDIRResource::writeText(std::string path, std::string text)
{
    const bfs::path destination(getRealPath(path));
    const auto staging = destination.parent_path() / bfs::unique_path(".doonlunacy-%%%%%%%%.tmp");

    try
    {
        std::ofstream file(staging.string());
        file << text;
        file.close();
        if (!file)
            throw std::runtime_error("Could not write resource " + destination.string());

        bfs::rename(staging, destination);
    }
    catch (...)
    {
        boost::system::error_code cleanupError;
        bfs::remove(staging, cleanupError);
        throw;
    }
}

// ------------------------------------------------------------------

PAKResource::PAKResource(bfs::path path)
    : Resource(path), m_fstream(path.string(), std::ios::in | std::ios::binary), m_pakfile(m_fstream)
{
}

PAKResource::~PAKResource()
{
    m_fstream.close();
}

eastwood::IStream& PAKResource::getFile(std::string path)
{
    m_pakfile.open(path);
    return m_pakfile;
}

bool PAKResource::exists(std::string path)
{
    return m_pakfile.exists(path);
}

// ------------------------------------------------------------------

ResMan::ResMan()
{

}

ResMan::~ResMan() = default;

bool ResMan::addRes(std::string name)
{
    bfs::path fullpath(Settings::Instance()->GetDataDir());
    fullpath /= name;
    LOG(LV_INFO, "ResMan", "Adding resource %s from %S...", name.c_str(), &(ConstString)fullpath.string());
    bfs::path file (fullpath);
    Resource *res = NULL;

    if (bfs::is_directory(file))
    {
	LOG(LV_INFO, "ResMan", "Using DIRResource for %s", name.c_str());
	res = new DIRResource(file);
    }
    else 
    {
	std::string pakname = file.string();
	pakname.append(".PAK");
	bfs::path pakpath (pakname);

	if (!bfs::is_regular_file(pakpath))
	{
	    LOG(LV_ERROR, "ResMan", "Neither DIR or PAK found for %s", name.c_str());
	    return false;
	}

	res = new PAKResource(pakpath);
    };

    return addRes(name, res);
}

bool ResMan::addRes(std::string name, Resource *res)
{
    std::unique_ptr<Resource> resource(res);
    m_resources[name] = std::move(resource);
    return true;
}

Resource* ResMan::getResource(std::string name, std::string& filename)
{
    const auto separator = name.find(':');
    if (separator == std::string::npos || separator == 0 || separator == name.size() - 1)
        return nullptr;

    const auto resourceName = name.substr(0, separator);
    filename = name.substr(separator + 1);

    LOG(LV_INFO, "ResMan", "Opening file from %s named %s...", resourceName.c_str(), filename.c_str());

    const auto entry = m_resources.find(resourceName);
    return entry == m_resources.end() ? nullptr : entry->second.get();
}

eastwood::IStream& ResMan::getFile(std::string name)
{
    std::string filename;
    Resource* res = getResource(name, filename);
    if (!res || !res->exists(filename))
        throw std::runtime_error("Missing game resource " + name +
                                 " in " + Settings::Instance()->GetDataDir());

    return res->getFile(filename);
}

bool ResMan::exists(std::string path)
{
    std::string filename;
    Resource* res = getResource(path, filename);

    if (res == NULL)
    {
	return false;
    };

    return res->exists(filename);
}

std::string ResMan::getRealPath(std::string path)
{
    std::string filename;
    Resource* resource = getResource(path, filename);
    if (!resource)
        throw std::runtime_error("Unknown resource " + path);

    return resource->getRealPath(filename);
}

std::string ResMan::readText(std::string name)
{
    std::string filename;
    Resource* res = getResource(name, filename);
    if (res == NULL) return "";

    assert(res != NULL);

    return res->readText(filename);
}

void ResMan::writeText(std::string name, std::string text)
{
    std::string filename;
    Resource* res = getResource(name, filename);
    if (res == NULL) 
    {
	LOG(LV_ERROR, "ResMan", "Resource not found!");
	assert(0);
	return;
    };

    if (!res->isWritable())
    {
	LOG(LV_ERROR, "ResMan", "Resource not writable!\n");
	assert(0);
	return;
    };

    res->writeText(filename, text);
}
