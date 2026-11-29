#include "ResMan.h"

#include "Log.h"
#include "Settings.h"
//#include "Log.h"

//#include "boost/filesystem/fstream.hpp"    // ditto

#include <eastwood/PakFile.h>

#include <boost/filesystem/path.hpp>
#include <boost/filesystem/operations.hpp>
#include <boost/format.hpp>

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
    bfs::path fullpath (m_path);
    fullpath /= path;

    mb_file.close();
    mb_file.clear();
    mb_file.open(fullpath.string(), std::ios::binary);
    m_stream = mb_file;
    return m_stream;
}

std::string DIRResource::readText(std::string path) 
{
    bfs::path fullpath (m_path);
    fullpath /= path;
    std::string file_contents;
    LOG(LV_INFO, "ResMan", "Opening file %s...", fullpath.string().c_str());
    std::ifstream file_stream(fullpath.string().c_str());

    assert( file_stream.is_open() );

    std::stringstream temp;
    temp << file_stream.rdbuf();

    file_contents = temp.str();
    //std::cout << file_contents << std::endl;

    return file_contents;
}

bool DIRResource::exists(std::string path)
{
    bfs::path fullpath(m_path);
    fullpath /= path;
    return bfs::exists(fullpath);
}

// ------------------------------------------------------------------

WritableDIRResource::WritableDIRResource(std::string path, bool writable) : DIRResource(path, writable)
{
    if(writable && !exists(path))
	bfs::create_directory(path);
}

void WritableDIRResource::writeText(std::string path, std::string text)
{
    bfs::path fullpath(m_path);
    fullpath /= path;

    std::ofstream file;
    file.open(fullpath.string().c_str());
    file << text;
    file.close();
}

// ------------------------------------------------------------------

PAKResource::PAKResource(bfs::path path) : Resource(path), m_fstream(path.string().c_str()), m_pakfile(m_fstream)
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

ResMan::~ResMan()
{
    ResList::iterator it;
    for (it = m_resources.begin();
	    it != m_resources.end();
	    ++it)
    {
	delete (it->second);
    };

    m_resources.clear();
}

bool ResMan::addRes(std::string name)
{
    bfs::path fullpath(Settings::Instance()->GetDataDir());
    fullpath /= name;
    LOG(LV_INFO, "ResMan", "Adding resource %s from %S...", name.c_str(), &(ConstString)fullpath.string());
    bfs::path file (fullpath);
    Resource *res = NULL;

    if (bfs::exists(file))
    {
	LOG(LV_INFO, "ResMan", "Using DIRResource for %s", name.c_str());
	res = new DIRResource(file);
    }
    else 
    {
	std::string pakname = file.string();
	pakname.append(".PAK");
	bfs::path pakpath (pakname);

	if (!bfs::exists(pakpath))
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
    m_resources[name.c_str()] = res;	

    return true;
}

Resource* ResMan::getResource(std::string name, std::string& filename)
{
    unsigned int p = name.find(':');
    assert(p != std::string::npos);

    std::string fsname = std::string(name, 0, p);
    filename = std::string(name, p+1, name.length() - fsname.length() - 1);

    LOG(LV_INFO, "ResMan", "Opening file from %s named %s...", fsname.c_str(), filename.c_str());

    auto entry = m_resources.find(fsname);
    Resource* res = entry == m_resources.end() ? nullptr : entry->second;

    if (res == NULL)
    {
	LOG(LV_WARNING, "ResMan", "Cannot find %s:%s", fsname.c_str(), filename.c_str());

	return NULL;
    };

    return res;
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
    Resource *res = getResource(path, filename);

    /*if (res == NULL)
	throw*/

    return res->getRealPath(filename);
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
