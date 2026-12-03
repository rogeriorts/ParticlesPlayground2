#include <solver/io_manager.h>

#include <H5Cpp.h>

#include <array>
#include <cstddef>
#include <optional>
#include <stdexcept>

namespace
{
// The HDF5 type of Real (double, or float in single precision)
H5::PredType real_type()
{
    return sizeof(Real) == sizeof(double) ? H5::PredType::NATIVE_DOUBLE
                                          : H5::PredType::NATIVE_FLOAT;
}

// A Real3 as the compound { x, y, z } of the original (get_real3_hdf5_type)
H5::CompType real3_type()
{
    H5::CompType const type(sizeof(Real3));
    type.insertMember("x", HOFFSET(Real3, x), real_type());
    type.insertMember("y", HOFFSET(Real3, y), real_type());
    type.insertMember("z", HOFFSET(Real3, z), real_type());
    return type;
}

// A NeighborsPair as the compound { home_id, near_id }
H5::CompType neighbors_pair_type()
{
    H5::CompType const type(sizeof(NeighborsPair));
    type.insertMember("home_id", HOFFSET(NeighborsPair, home_id), H5::PredType::NATIVE_INT32);
    type.insertMember("near_id", HOFFSET(NeighborsPair, near_id), H5::PredType::NATIVE_INT32);
    return type;
}

// Calls `action` with the HDF5 type, in memory and in the file, of a quantity type. The type
// is passed by reference: a CompType copied into a DataType would lose its compound part.
template <class Action> void with_hdf5_type(QuantityDataType type, Action action)
{
    switch (type)
    {
    case QuantityDataType::real:
        action(real_type());
        return;
    case QuantityDataType::real3:
        action(real3_type());
        return;
    case QuantityDataType::int16:
        action(H5::PredType::NATIVE_INT16);
        return;
    case QuantityDataType::boolean: // HDF5 has no bool: one byte, 0 or 1. Signed, so that any
        // integer of another file converts to a byte that is 0 only for 0 (HDF5 clips -1 to 0
        // for an unsigned byte)
        action(H5::PredType::NATIVE_INT8);
        return;
    case QuantityDataType::int32:
        action(H5::PredType::NATIVE_INT32);
        return;
    case QuantityDataType::neighbors_pair:
        action(neighbors_pair_type());
        return;
    }
    throw std::logic_error("io manager: unknown data type");
}

H5T_class_t hdf5_class(QuantityDataType type)
{
    switch (type)
    {
    case QuantityDataType::real:
        return H5T_FLOAT;
    case QuantityDataType::real3:
    case QuantityDataType::neighbors_pair:
        return H5T_COMPOUND;
    case QuantityDataType::int16:
    case QuantityDataType::boolean:
    case QuantityDataType::int32:
        return H5T_INTEGER;
    }
    throw std::logic_error("io manager: unknown data type");
}

// A bool must be the byte 0 or 1: any other byte read from a file becomes 1 (true)
void make_valid_booleans(void *bytes, std::size_t count)
{
    auto *values = static_cast<unsigned char *>(bytes);
    for (std::size_t index = 0; index < count; ++index)
    {
        values[index] = values[index] != 0 ? 1 : 0; // NOLINT: the bytes of the quantity
    }
}

// HDF5 takes file names in UTF-8
std::string hdf5_file_name(const std::filesystem::path &path)
{
    const auto utf8 = path.u8string();
    return {utf8.begin(), utf8.end()};
}

void write_dataset(const H5::Group &group, const std::string &name, const H5::DataType &type,
                   std::size_t count, const void *data)
{
    const std::array<hsize_t, 1> dimensions{static_cast<hsize_t>(count)};
    const H5::DataSpace space(1, dimensions.data());
    const H5::DataSet dataset = group.createDataSet(name, type, space);
    if (count > 0)
    {
        dataset.write(data, type);
    }
}

// The length of a one dimensional dataset
hsize_t dataset_length(const H5::DataSet &dataset, const std::string &path)
{
    const H5::DataSpace space = dataset.getSpace();
    if (space.getSimpleExtentNdims() != 1)
    {
        throw std::runtime_error("the dataset " + path + " must have one dimension");
    }
    hsize_t length = 0;
    space.getSimpleExtentDims(&length);
    return length;
}

// Runs `action`; an HDF5 or file system error becomes "<what> <path>: <reason>"
template <class Action>
auto with_file_errors(const std::string &what, const std::filesystem::path &path, Action action)
{
    try
    {
        H5::Exception::dontPrint(); // errors are reported by the exceptions
        return action();
    }
    catch (const H5::Exception &e)
    {
        throw std::runtime_error(what + " " + path.string() + ": " + e.getDetailMsg());
    }
    catch (const std::filesystem::filesystem_error &e)
    {
        throw std::runtime_error(what + " " + path.string() + ": " + e.what());
    }
    catch (const std::logic_error &)
    {
        throw;
    }
    catch (const std::runtime_error &e)
    {
        throw std::runtime_error(what + " " + path.string() + ": " + e.what());
    }
}
} // namespace

void PlaygroundIOManager::set_project_folder(const std::filesystem::path &folder, IOMode io_mode)
{
    if (folder.empty())
    {
        throw std::runtime_error("io manager: the project folder has no name");
    }
    const std::filesystem::path outputs = folder / outputs_folder_name;
    if (io_mode == IOMode::write)
    {
        std::error_code error;
        std::filesystem::create_directories(outputs, error);
        if (error)
        {
            throw std::runtime_error("cannot create the folder " + outputs.string() + ": " +
                                     error.message());
        }
    }
    else if (!std::filesystem::is_directory(outputs))
    {
        throw std::runtime_error("the results folder " + outputs.string() + " does not exist");
    }
    project_folder = folder;
}

void PlaygroundIOManager::require_project_folder() const
{
    if (!has_project_folder())
    {
        throw std::logic_error("io manager: no project folder was set");
    }
}

std::filesystem::path PlaygroundIOManager::get_outputs_folder() const
{
    require_project_folder();
    return project_folder / outputs_folder_name;
}

std::filesystem::path PlaygroundIOManager::get_output_path(int index) const
{
    return get_outputs_folder() / ("output" + std::to_string(index) + ".h5");
}

std::filesystem::path PlaygroundIOManager::get_timeset_path() const
{
    return get_outputs_folder() / timeset_file_name;
}

void PlaygroundIOManager::write_output(const QuantitiesManager &quantities, int index) const
{
    const std::filesystem::path path = get_output_path(index);
    with_file_errors(
        "cannot write the output file", path,
        [&]
        {
            const H5::H5File file(hdf5_file_name(path), H5F_ACC_TRUNC);
            for (std::size_t scope_index = 0; scope_index < number_of_quantity_scopes;
                 ++scope_index)
            {
                const auto scope = static_cast<QuantityScope>(scope_index);
                std::optional<H5::Group> group; // created with its first quantity
                for (const QuantityInfo &info : quantity_table)
                {
                    if (info.scope != scope || !info.saved_on_disk ||
                        !quantities.is_enabled(info.quantity))
                    {
                        continue;
                    }
                    if (!quantities.is_on(info.quantity, RunMode::cpu))
                    {
                        throw std::runtime_error(std::string(info.name) +
                                                 " is only on the GPU: copy it to the CPU "
                                                 "before writing");
                    }
                    if (!group.has_value())
                    {
                        group = file.createGroup(std::string(name_of(scope)));
                    }
                    with_hdf5_type(info.data_type,
                                   [&](const H5::DataType &type)
                                   {
                                       write_dataset(*group, std::string(info.name), type,
                                                     quantities.get_scope_size(scope),
                                                     quantities.get_quantity_bytes(info.quantity,
                                                                                   RunMode::cpu));
                                   });
                }
            }
        });
}

void PlaygroundIOManager::read_output(int index, QuantitiesManager &quantities) const
{
    const std::filesystem::path path = get_output_path(index);
    with_file_errors(
        "cannot read the output file", path,
        [&]
        {
            if (!std::filesystem::exists(path))
            {
                throw std::runtime_error("the file does not exist");
            }
            const H5::H5File file(hdf5_file_name(path), H5F_ACC_RDONLY);
            const std::string mandatory = std::string(name_of(QuantityScope::particle_data)) + "/" +
                                          std::string(name_of(Quantity::particle_positions));
            if (!file.nameExists(std::string(name_of(QuantityScope::particle_data))) ||
                !file.nameExists(mandatory))
            {
                throw std::runtime_error("the mandatory dataset " + mandatory + " is missing");
            }

            quantities.reset();
            for (std::size_t scope_index = 0; scope_index < number_of_quantity_scopes;
                 ++scope_index)
            {
                const auto scope = static_cast<QuantityScope>(scope_index);
                const std::string scope_name(name_of(scope));
                if (!file.nameExists(scope_name))
                {
                    continue;
                }
                const H5::Group group = file.openGroup(scope_name);
                std::optional<hsize_t> scope_length; // from its first dataset
                for (const QuantityInfo &info : quantity_table)
                {
                    const std::string name(info.name);
                    if (info.scope != scope || !group.nameExists(name))
                    {
                        continue;
                    }
                    std::string dataset_path = scope_name;
                    dataset_path.append("/").append(name);
                    const H5::DataSet dataset = group.openDataSet(name);
                    if (dataset.getTypeClass() != hdf5_class(info.data_type))
                    {
                        throw std::runtime_error("the dataset " + dataset_path +
                                                 " is not of the expected type");
                    }
                    const hsize_t length = dataset_length(dataset, dataset_path);
                    if (!scope_length.has_value())
                    {
                        scope_length = length;
                        quantities.set_scope_size(scope, static_cast<std::size_t>(length));
                    }
                    else if (length != *scope_length)
                    {
                        throw std::runtime_error("the datasets of " + scope_name +
                                                 " do not have the same length");
                    }
                    switch (info.data_type)
                    {
                    case QuantityDataType::real:
                        quantities.enable_quantity<Real>(info.quantity, RunMode::cpu);
                        break;
                    case QuantityDataType::real3:
                        quantities.enable_quantity<Real3>(info.quantity, RunMode::cpu);
                        break;
                    case QuantityDataType::int16:
                        quantities.enable_quantity<std::int16_t>(info.quantity, RunMode::cpu);
                        break;
                    case QuantityDataType::boolean:
                        quantities.enable_quantity<bool>(info.quantity, RunMode::cpu);
                        break;
                    case QuantityDataType::int32:
                        quantities.enable_quantity<std::int32_t>(info.quantity, RunMode::cpu);
                        break;
                    case QuantityDataType::neighbors_pair:
                        quantities.enable_quantity<NeighborsPair>(info.quantity, RunMode::cpu);
                        break;
                    }
                    if (length > 0)
                    {
                        void *destination =
                            quantities.get_quantity_bytes(info.quantity, RunMode::cpu);
                        with_hdf5_type(info.data_type, [&](const H5::DataType &type)
                                       { dataset.read(destination, type); });
                        if (info.data_type == QuantityDataType::boolean)
                        {
                            make_valid_booleans(destination, static_cast<std::size_t>(length));
                        }
                    }
                }
            }
        });
}

void PlaygroundIOManager::write_timeset(const std::vector<Real> &times) const
{
    const std::filesystem::path path = get_timeset_path();
    with_file_errors("cannot write the timeset file", path,
                     [&]
                     {
                         const H5::H5File file(hdf5_file_name(path), H5F_ACC_TRUNC);
                         write_dataset(file.openGroup("/"), timeset_dataset_name, real_type(),
                                       times.size(), times.data());
                     });
}

std::vector<Real> PlaygroundIOManager::read_timeset() const
{
    const std::filesystem::path path = get_timeset_path();
    return with_file_errors("cannot read the timeset file", path,
                            [&]
                            {
                                if (!std::filesystem::exists(path))
                                {
                                    throw std::runtime_error("the file does not exist");
                                }
                                const H5::H5File file(hdf5_file_name(path), H5F_ACC_RDONLY);
                                if (!file.nameExists(timeset_dataset_name))
                                {
                                    throw std::runtime_error(std::string("the dataset ") +
                                                             timeset_dataset_name + " is missing");
                                }
                                const H5::DataSet dataset = file.openDataSet(timeset_dataset_name);
                                if (dataset.getTypeClass() != H5T_FLOAT)
                                {
                                    throw std::runtime_error(std::string("the dataset ") +
                                                             timeset_dataset_name +
                                                             " is not of the expected type");
                                }
                                std::vector<Real> times(static_cast<std::size_t>(
                                    dataset_length(dataset, timeset_dataset_name)));
                                if (!times.empty())
                                {
                                    dataset.read(times.data(), real_type());
                                }
                                return times;
                            });
}
