#include <version>
#if !defined(__cpp_lib_modules)
#include <exception>
#include <new>
#include <stdexcept>

#include <algorithm>

#include <system_error>
#endif
#include "fyuu_error.hpp"

#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine {
	void WriteError(Fyuu_ErrorBuffer* error, std::string_view message) noexcept {
		if (!error) {
			return;
		}
		error->length = message.size();
		if (!error->data || error->capacity == 0u) {
			return;
		}
		auto count = std::min(message.size(), error->capacity - 1u);
		if (count < message.size()) {
			while (count != 0u && (static_cast<unsigned char>(message[count]) & 0xc0u) == 0x80u) {
				--count;
			}
		}
		if (count != 0u) {
			std::copy_n(message.data(), count, error->data);
		}
		error->data[count] = '\0';
	}

	Fyuu_Result TranslateCurrentException(Fyuu_ErrorBuffer* error) noexcept {
		try {
			throw;
		} catch (std::bad_alloc const& failure) {
			WriteError(error, failure.what());
			return FYUU_RESULT_BAD_ALLOC;
		} catch (std::invalid_argument const& failure) {
			WriteError(error, failure.what());
			return FYUU_RESULT_INVALID_ARGUMENT;
		} catch (std::out_of_range const& failure) {
			WriteError(error, failure.what());
			return FYUU_RESULT_OUT_OF_RANGE;
		} catch (std::length_error const& failure) {
			WriteError(error, failure.what());
			return FYUU_RESULT_LENGTH_ERROR;
		} catch (std::domain_error const& failure) {
			WriteError(error, failure.what());
			return FYUU_RESULT_DOMAIN_ERROR;
		} catch (std::logic_error const& failure) {
			WriteError(error, failure.what());
			return FYUU_RESULT_LOGIC_ERROR;
		} catch (std::system_error const& failure) {
			WriteError(error, failure.what());
			return FYUU_RESULT_SYSTEM_ERROR;
		} catch (std::overflow_error const& failure) {
			WriteError(error, failure.what());
			return FYUU_RESULT_OVERFLOW_ERROR;
		} catch (std::underflow_error const& failure) {
			WriteError(error, failure.what());
			return FYUU_RESULT_UNDERFLOW_ERROR;
		} catch (std::range_error const& failure) {
			WriteError(error, failure.what());
			return FYUU_RESULT_RANGE_ERROR;
		} catch (std::runtime_error const& failure) {
			WriteError(error, failure.what());
			return FYUU_RESULT_RUNTIME_ERROR;
		} catch (std::exception const& failure) {
			WriteError(error, failure.what());
			return FYUU_RESULT_EXCEPTION;
		} catch (...) {
			WriteError(error, "Unknown exception");
			return FYUU_RESULT_UNKNOWN_ERROR;
		}
	}
} // namespace fyuu_engine
