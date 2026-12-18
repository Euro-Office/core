/*
 * SPDX-FileCopyrightText: Euro-Office contributors
 * Modified by Euro-Office contributors, see MODIFICATIONS.txt
 */

#ifndef _BUILD_NATIVE_CONTROL_V8_BASE_H_
#define _BUILD_NATIVE_CONTROL_V8_BASE_H_

#ifdef V8_INSPECTOR
#include "inspector/inspector_pool.h"
#endif

#include "../js_embed.h"
#include "../js_base.h"
#include "../js_base_p.h"
#include "../js_logger.h"
#include <iostream>
#include <stack>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <set>

#ifdef __ANDROID__
#ifndef DISABLE_MEMORY_LIMITATION
#define DISABLE_MEMORY_LIMITATION
#endif
#endif

#include "v8.h"
#include "libplatform/libplatform.h"

#ifndef DISABLE_MEMORY_LIMITATION
#include "src/base/sys-info.h"
#endif

#ifdef V8_VERSION_89_PLUS
#define kV8NormalString v8::NewStringType::kNormal
#define kV8ProduceCodeCache v8::ScriptCompiler::kEagerCompile
#define V8ContextFirstArg CV8Worker::GetCurrentContext(),
#define V8ContextOneArg CV8Worker::GetCurrentContext()
#define V8IsolateFirstArg CV8Worker::GetCurrent(),
#define V8IsolateOneArg CV8Worker::GetCurrent()
#define V8ToChecked ToChecked
#ifdef V8_VERSION_121_PLUS
#define V8ExternalValue(field) (field)->Value(v8::kExternalPointerTypeTagDefault)
#else
#define V8ExternalValue(field) (field)->Value()
#endif
#else
#define kV8NormalString v8::NewStringType::kNormal
#define kV8ProduceCodeCache v8::ScriptCompiler::kProduceCodeCache
#define V8ContextFirstArg CV8Worker::GetCurrentContext(),
#define V8ContextOneArg CV8Worker::GetCurrentContext()
#define V8IsolateFirstArg
#define V8IsolateOneArg CV8Worker::GetCurrent()
#ifdef V8_OS_XP
#define V8ToChecked FromJust
#else
#define V8ToChecked ToChecked
#endif
#define V8ExternalValue(field) (field)->Value()
#endif

v8::Local<v8::String> CreateV8String(v8::Isolate* i, const char* str, const int& len = -1);
v8::Local<v8::String> CreateV8String(v8::Isolate* i, const std::string& str);

// The v8::External holding the native object of an embedded object. Newer V8
// returns internal fields as v8::Data, not v8::Value.
inline v8::Local<v8::External> GetEmbedField(const v8::Local<v8::Object>& obj)
{
	return obj->GetInternalField(0).As<v8::Value>().As<v8::External>();
}

// The embedded object in field 0 of obj, or NULL when there is none. Objects
// of the script can have fields of their own (array buffers, typed arrays,
// data views). One the script freed with FreeEmbedObject counts as none,
// unless bWithFreed (for deleting it when the context ends).
inline NSJSBase::CJSEmbedObject* GetEmbedObjectOf(const v8::Local<v8::Object>& obj, bool bWithFreed = false)
{
	if (obj.IsEmpty() || obj->InternalFieldCount() < 1)
		return NULL;
	v8::Local<v8::Value> field = obj->GetInternalField(0).As<v8::Value>();
	if (field.IsEmpty() || !field->IsExternal())
		return NULL;
	NSJSBase::CJSEmbedObject* pEmbed = static_cast<NSJSBase::CJSEmbedObject*>(V8ExternalValue(field.As<v8::External>()));
	if (pEmbed && !bWithFreed && pEmbed->IsFreedByScript())
		return NULL;
	return pEmbed;
}

#ifdef __ANDROID__

//#ifdef _DEBUG
#define ANDROID_LOGS
//#endif

#ifdef ANDROID_LOGS
#include <android/log.h>
#define  LOGW(...)  __android_log_print(ANDROID_LOG_WARN, "js", __VA_ARGS__)
#define  LOGE(...)  __android_log_print(ANDROID_LOG_ERROR, "js", __VA_ARGS__)
#ifdef _DEBUG
#define  LOGD(...)  __android_log_print(ANDROID_LOG_DEBUG, "js", __VA_ARGS__)
#else
// should be disabled for release builds
#define  LOGD(...)
#endif	// _DEBUG
#endif	// ANDROID_LOGS

#endif

#ifdef V8_OS_XP
class MallocArrayBufferAllocator : public v8::ArrayBuffer::Allocator
{
public:
	virtual void* Allocate(size_t length)
	{
		void* ret = malloc(length);
		memset(ret, 0, length);
		return ret;
	}
	virtual void* AllocateUninitialized(size_t length)
	{
		return malloc(length);
	}
	virtual void Free(void* data, size_t length)
	{
		free(data);
	}
};
#endif

class CV8Initializer
{
private:
#ifdef V8_VERSION_89_PLUS
	std::unique_ptr<v8::Platform> m_platform;
#else
	v8::Platform* m_platform;
#endif
	v8::ArrayBuffer::Allocator* m_pAllocator;
	bool m_bUseInspector = false;

public:
	v8::Platform* getPlatform()
	{
#ifdef V8_VERSION_89_PLUS
		return m_platform.get();
#else
		return m_platform;
#endif
	}

	bool isInspectorUsed()
	{
		return m_bUseInspector;
	}

	CV8Initializer(const std::wstring& sDirectory = L"")
	{
		std::wstring sPrW = sDirectory.empty() ? NSFile::GetProcessPath() : sDirectory;
		std::string sPrA = U_TO_UTF8(sPrW);

		m_pAllocator = NULL;

#ifndef V8_OS_XP
		v8::V8::InitializeICUDefaultLocation(sPrA.c_str());
		v8::V8::InitializeExternalStartupData(sPrA.c_str());
	#ifdef V8_VERSION_89_PLUS
		m_platform = v8::platform::NewDefaultPlatform();
		v8::V8::InitializePlatform(m_platform.get());
	#else
		m_platform = v8::platform::CreateDefaultPlatform();
		v8::V8::InitializePlatform(m_platform);
	#endif
		v8::V8::Initialize();
#else
		m_platform = v8::platform::CreateDefaultPlatform();
		v8::V8::InitializePlatform(m_platform);
		v8::V8::Initialize();
		v8::V8::InitializeICU();
#endif

		std::string sInspectorEnabled = NSSystemUtils::GetEnvVariableA(L"V8_USE_INSPECTOR");
		if (!sInspectorEnabled.empty() && "0" != sInspectorEnabled)
			m_bUseInspector = true;
	}

	void Dispose()
	{
#ifndef V8_VERSION_89_PLUS
		if (!m_platform)
			return;
#else
		if (!m_platform.get())
			return;
#endif

		v8::V8::Dispose();
	#ifdef V8_VERSION_121_PLUS
		v8::V8::DisposePlatform();
	#else
		v8::V8::ShutdownPlatform();
	#endif
		if (m_pAllocator)
			delete m_pAllocator;

#ifndef V8_VERSION_89_PLUS
		delete m_platform;
		m_platform = NULL;
#else
		m_platform.reset();
#endif
	}

	~CV8Initializer()
	{
		Dispose();
	}

	v8::ArrayBuffer::Allocator* getAllocator()
	{
		return m_pAllocator;
	}

	v8::Isolate* CreateNew(v8::StartupData* startupData = nullptr)
	{
		v8::Isolate::CreateParams create_params;
#ifndef V8_OS_XP
		m_pAllocator = v8::ArrayBuffer::Allocator::NewDefaultAllocator();
#else
		m_pAllocator = new MallocArrayBufferAllocator();
#endif
		create_params.array_buffer_allocator = m_pAllocator;

#ifndef DISABLE_MEMORY_LIMITATION
		int64_t nMaxVirtualMemory = v8::base::SysInfo::AmountOfVirtualMemory();
#ifdef V8_VERSION_121_PLUS
		// V8 makes the code range 1/8 of this limit and requires that to be
		// page aligned, so keep the limit a multiple of 8 MB. 0 (no limit)
		// leaves the code range at V8's default.
		nMaxVirtualMemory &= ~(int64_t)(8 * 1024 * 1024 - 1);
#else
		if (0 == nMaxVirtualMemory)
			nMaxVirtualMemory = 4000000000; // 4Gb
#endif

		create_params.constraints.ConfigureDefaults(
					v8::base::SysInfo::AmountOfPhysicalMemory(),
					nMaxVirtualMemory);
#endif

#ifdef V8_SUPPORT_SNAPSHOTS
		create_params.snapshot_blob = startupData;
#endif

		return v8::Isolate::New(create_params);
	}
};

class CV8Worker
{
public:
	CV8Worker() {}
	~CV8Worker() {}

	static std::wstring m_sExternalDirectory;

	static CV8Initializer& getInitializer()
	{
		static CV8Initializer oInitializer(m_sExternalDirectory);
		return oInitializer;
	}

	static void Dispose()
	{
		getInitializer().Dispose();
	}

	static v8::Isolate* GetCurrent()
	{
		return v8::Isolate::GetCurrent();
	}
	static v8::Local<v8::Context> GetCurrentContext()
	{
		return v8::Isolate::GetCurrent()->GetCurrentContext();
	}
};

namespace NSJSBase
{

	template<typename V, typename B>
	class CJSValueV8Template : public B
	{
	public:
		v8::Local<V> value;

		CJSValueV8Template()
		{
		}

		CJSValueV8Template(const v8::Local<V>& _value)
		{
			value = _value;
		}

	public:

		virtual ~CJSValueV8Template()
		{
			value.Clear();
		}

		virtual bool isUndefined()
		{
			return value.IsEmpty() ? false : value->IsUndefined();
		}
		virtual bool isNull()
		{
			return value.IsEmpty() ? false : value->IsNull();
		}
		virtual bool isBool()
		{
			return value.IsEmpty() ? false : value->IsBoolean();
		}
		virtual bool isNumber()
		{
			return value.IsEmpty() ? false : value->IsNumber();
		}
		virtual bool isString()
		{
			return value.IsEmpty() ? false : value->IsString();
		}
		virtual bool isArray()
		{
			return value.IsEmpty() ? false : value->IsArray();
		}
		virtual bool isTypedArray()
		{
			return value.IsEmpty() ? false : value->IsTypedArray();
		}
		virtual bool isObject()
		{
			return value.IsEmpty() ? false : value->IsObject();
		}
		virtual bool isFunction()
		{
			return value.IsEmpty() ? false : value->IsFunction();
		}
		virtual bool isEmpty()
		{
			return value.IsEmpty();
		}

		virtual void doUndefined()
		{
		}

		virtual void doNull()
		{
		}

		virtual bool toBool()
		{
			return false;
		}

		virtual int toInt32()
		{
			return 0;
		}

		virtual unsigned int toUInt32()
		{
			return 0;
		}

		virtual double toDouble()
		{
			return 0;
		}

		virtual std::string toStringA()
		{
			return "";
		}

		virtual std::wstring toStringW()
		{
			return L"";
		}

		virtual JSSmart<CJSObject> toObject();
		virtual JSSmart<CJSArray> toArray();
		virtual JSSmart<CJSTypedArray> toTypedArray();
		virtual JSSmart<CJSFunction> toFunction();
	};

	class CJSValueV8TemplatePrimitive : public CJSValueV8Template<v8::Value, CJSValue>
	{
	public:
		CJSValueV8TemplatePrimitive()
		{
		}
		CJSValueV8TemplatePrimitive(const v8::Local<v8::Value>& _value) : CJSValueV8Template<v8::Value, CJSValue>(_value)
		{
		}

		virtual ~CJSValueV8TemplatePrimitive()
		{
			value.Clear();
		}

		virtual void doUndefined()
		{
			value = v8::Undefined(CV8Worker::GetCurrent());
		}

		virtual void doNull()
		{
			value = v8::Null(CV8Worker::GetCurrent());
		}

		virtual bool toBool()
		{
#ifdef V8_VERSION_89_PLUS
			return value.IsEmpty() ? false : value->BooleanValue(V8IsolateOneArg);
#else
			return value.IsEmpty() ? false : value->BooleanValue(V8ContextOneArg).V8ToChecked();
#endif
		}

		virtual int toInt32()
		{
			// valueOf of the script may throw: then 0, and the error stays pending
			return value.IsEmpty() ? 0 : value->Int32Value(V8ContextOneArg).FromMaybe(0);
		}

		virtual unsigned int toUInt32()
		{
			return value.IsEmpty() ? 0 : value->Uint32Value(V8ContextOneArg).FromMaybe(0);
		}

		virtual double toDouble()
		{
			return value.IsEmpty() ? 0 : value->NumberValue(V8ContextOneArg).FromMaybe(0.0);
		}

		virtual std::string toStringA()
		{
			if (value.IsEmpty())
				return "";

			v8::String::Utf8Value data(V8IsolateFirstArg value);
			if (NULL == *data)
				return "";

			return std::string((char*)(*data), data.length());
		}

		virtual std::wstring toStringW()
		{
			if (value.IsEmpty())
				return L"";

			v8::String::Utf8Value data(V8IsolateFirstArg value);
			if (NULL == *data)
				return L"";

			return NSFile::CUtf8Converter::GetUnicodeStringFromUTF8((BYTE*)(*data), data.length());
		}
	};

	typedef CJSValueV8TemplatePrimitive CJSValueV8;

	class CJSObjectV8 : public CJSValueV8Template<v8::Object, CJSObject>
	{
	public:
		CJSObjectV8()
		{
		}

		virtual ~CJSObjectV8()
		{
			value.Clear();
		}

		virtual JSSmart<CJSValue> get(const char* name)
		{
			CJSValueV8* _value = new CJSValueV8();
			v8::Local<v8::String> _name = CreateV8String(CV8Worker::GetCurrent(), name);
			// A getter of the script may throw: then the value is undefined.
			v8::Local<v8::Value> result;
			if (!value->Get(V8ContextFirstArg _name).ToLocal(&result))
				result = v8::Undefined(CV8Worker::GetCurrent());
			_value->value = result;
			return _value;
		}

		virtual void set(const char* name, JSSmart<CJSValue> value_param)
		{
			CJSValueV8* _value = static_cast<CJSValueV8*>(value_param.GetPointer());
			v8::Local<v8::String> _name = CreateV8String(CV8Worker::GetCurrent(), name);
			value->Set(V8ContextFirstArg _name, _value->value);
		}

		virtual void set(const char* name, const int& _value)
		{
			v8::Isolate* isolate = CV8Worker::GetCurrent();
			v8::Local<v8::String> _name = CreateV8String(CV8Worker::GetCurrent(), name);
			value->Set(V8ContextFirstArg _name, v8::Integer::New(isolate, _value));
		}

		virtual void set(const char* name, const double& _value)
		{
			v8::Isolate* isolate = CV8Worker::GetCurrent();
			v8::Local<v8::String> _name = CreateV8String(CV8Worker::GetCurrent(), name);
			value->Set(V8ContextFirstArg _name, v8::Number::New(isolate, _value));
		}

		virtual std::vector<std::string> getPropertyNames()
		{
			v8::Local<v8::Context> context = CV8Worker::GetCurrentContext();
			std::vector<std::string> ret;
			// A proxy or getter of the script may throw: those names are left out.
			v8::Local<v8::Array> names;
			if (!value->GetPropertyNames(context).ToLocal(&names))
				return ret;
			uint32_t len = names->Length();

			for (uint32_t i = 0; i < len; i++)
			{
				v8::Local<v8::Value> propertyName;
				v8::Local<v8::Value> propertyValue;
				if (!names->Get(context, i).ToLocal(&propertyName) || !value->Get(context, propertyName).ToLocal(&propertyValue))
					continue;
				// skip undefined properties
				if (propertyValue->IsUndefined())
					continue;
				CJSValueV8 _value;
				_value.value = propertyName;
				ret.push_back(_value.toStringA());
			}

			return ret;
		}

		virtual CJSEmbedObject* getNative()
		{
			return GetEmbedObjectOf(value);
		}

		virtual JSSmart<CJSValue> call_func(const char* name, const int argc = 0, JSSmart<CJSValue> argv[] = NULL)
		{
#ifdef V8_INSPECTOR
			if (CV8Worker::getInitializer().isInspectorUsed())
				CInspectorPool::get().getInspector(V8IsolateOneArg).startAgent(false);
#endif

			LOGGER_START

			v8::Local<v8::String> _name = CreateV8String(CV8Worker::GetCurrent(), name);
			v8::Local<v8::Value> _func;
			// A getter of the script may throw: then there is nothing to call.
			bool bFound = value->Get(V8ContextFirstArg _name).ToLocal(&_func);

			CJSValueV8* _return = new CJSValueV8();
			if (bFound && _func->IsFunction())
			{
				v8::Local<v8::Function> _funcN = v8::Local<v8::Function>::Cast(_func);

				if (0 == argc)
				{
					v8::MaybeLocal<v8::Value> retValue = _funcN->Call(V8ContextFirstArg value, 0, NULL);
					if (!retValue.IsEmpty())
						_return->value = retValue.ToLocalChecked();
				}
				else
				{
					v8::Local<v8::Value>* args = new v8::Local<v8::Value>[argc];
					for (int i = 0; i < argc; ++i)
					{
						CJSValueV8* _value_arg = static_cast<CJSValueV8*>(argv[i].operator ->());
						args[i] = _value_arg->value;
					}
					v8::MaybeLocal<v8::Value> retValue = _funcN->Call(V8ContextFirstArg value, argc, args);
					if (!retValue.IsEmpty())
						_return->value = retValue.ToLocalChecked();
					RELEASEARRAYOBJECTS(args);
				}
			}

			LOGGER_LAP_NAME(name)

			JSSmart<CJSValue> _ret = _return;
			return _ret;
		}

		virtual JSSmart<CJSValue> toValue()
		{
			CJSValueV8* _value = new CJSValueV8();
			_value->value = value;
			return _value;
		}
	};

	class CJSArrayV8 : public CJSValueV8Template<v8::Array, CJSArray>
	{
	public:
		int m_count;
	public:
		CJSArrayV8()
		{
			m_count = 0;
		}
		virtual ~CJSArrayV8()
		{
			value.Clear();
		}

		virtual int getCount()
		{
			return value->Length();
		}

		virtual JSSmart<CJSValue> get(const int& index)
		{
			CJSValueV8* _value = new CJSValueV8();
			// A getter of the script may throw: then the value is undefined.
			v8::Local<v8::Value> result;
			if (value->Get(V8ContextFirstArg index).ToLocal(&result))
				_value->value = result;
			else
				_value->value = v8::Undefined(CV8Worker::GetCurrent());
			return _value;
		}

		virtual void set(const int& index, JSSmart<CJSValue> value_param)
		{
			CJSValueV8* _value = static_cast<CJSValueV8*>(value_param.GetPointer());
			value->Set(V8ContextFirstArg index, _value->value);
		}

		virtual void add(JSSmart<CJSValue> value_param)
		{
			CJSValueV8* _value = static_cast<CJSValueV8*>(value_param.GetPointer());
			value->Set(V8ContextFirstArg getCount(), _value->value);
		}

		virtual void set(const int& index, const int& _value)
		{
			value->Set(V8ContextFirstArg index, v8::Integer::New(CV8Worker::GetCurrent(), _value));
		}

		virtual void set(const int& index, const double& _value)
		{
			value->Set(V8ContextFirstArg index, v8::Number::New(CV8Worker::GetCurrent(), _value));
		}

		virtual void add_null()
		{
			value->Set(V8ContextFirstArg m_count++, v8::Null(CV8Worker::GetCurrent()));
		}

		virtual void add_undefined()
		{
			value->Set(V8ContextFirstArg m_count++, v8::Undefined(CV8Worker::GetCurrent()));
		}

		virtual void add_bool(const bool& _value)
		{
			value->Set(V8ContextFirstArg m_count++, v8::Boolean::New(CV8Worker::GetCurrent(), _value));
		}

		virtual void add_byte(const BYTE& _value)
		{
			value->Set(V8ContextFirstArg m_count++, v8::Integer::New(CV8Worker::GetCurrent(), (int)_value));
		}

		virtual void add_int(const int& _value)
		{
			value->Set(V8ContextFirstArg m_count++, v8::Integer::New(CV8Worker::GetCurrent(), _value));
		}

		virtual void add_double(const double& _value)
		{
			value->Set(V8ContextFirstArg m_count++, v8::Number::New(CV8Worker::GetCurrent(), _value));
		}

		virtual void add_stringa(const std::string& _value)
		{
			value->Set(V8ContextFirstArg m_count++, CreateV8String(CV8Worker::GetCurrent(), _value));
		}

		virtual void add_string(const std::wstring& _value)
		{
			std::string sReturn = NSFile::CUtf8Converter::GetUtf8StringFromUnicode(_value);
			add_stringa(sReturn);
		}

		virtual JSSmart<CJSValue> toValue()
		{
			CJSValueV8* _value = new CJSValueV8();
			_value->value = value;
			return _value;
		}
	};

#ifdef V8_VERSION_89_PLUS
	#define V8_ARRAY_BUFFER_USE_BACKING_STORE
#endif

#ifdef V8_ARRAY_BUFFER_USE_BACKING_STORE
	static void V8AllocatorDeleter(void* data, size_t length, void*)
	{
		NSAllocator::Free((unsigned char*)data, length);
	}
#endif

	class CJSTypedArrayV8 : public CJSValueV8Template<v8::Uint8Array, CJSTypedArray>
	{
	public:
		CJSTypedArrayV8(BYTE* data = NULL, int count = 0, const bool& isExternalize = true)
		{
			if (0 < count)
			{
#ifdef V8_ARRAY_BUFFER_USE_BACKING_STORE
				std::shared_ptr<v8::BackingStore> backing_store =
						v8::ArrayBuffer::NewBackingStore((void*)data, (size_t)count,
														 isExternalize ? v8::BackingStore::EmptyDeleter : V8AllocatorDeleter,
														 nullptr);
				v8::Local<v8::ArrayBuffer> oArrayBuffer = v8::ArrayBuffer::New(CV8Worker::GetCurrent(), backing_store);
				value = v8::Uint8Array::New(oArrayBuffer, 0, (size_t)count);
#else
				v8::Local<v8::ArrayBuffer> _buffer = v8::ArrayBuffer::New(CV8Worker::GetCurrent(), (void*)data, (size_t)count,
																		  isExternalize ? v8::ArrayBufferCreationMode::kExternalized : v8::ArrayBufferCreationMode::kInternalized);
				value = v8::Uint8Array::New(_buffer, 0, (size_t)count);
#endif
			}
		}
		virtual ~CJSTypedArrayV8()
		{
			value.Clear();
		}

		virtual int getCount()
		{
			return (int)value->ByteLength();
		}

		virtual CJSDataBuffer getData()
		{
			CJSDataBuffer buffer;
#ifdef V8_ARRAY_BUFFER_USE_BACKING_STORE
			std::shared_ptr<v8::BackingStore> contents = value->Buffer()->GetBackingStore();
			buffer.Data = (BYTE*)contents->Data();
			buffer.Len = contents->ByteLength();
#else
			v8::ArrayBuffer::Contents contents = value->Buffer()->GetContents();
			buffer.Data = (BYTE*)contents.Data();
			buffer.Len = contents.ByteLength();
#endif
			buffer.IsExternalize = false;
			return buffer;
		}

		virtual JSSmart<CJSValue> toValue()
		{
			CJSValueV8* _value = new CJSValueV8();
			_value->value = value;
			return _value;
		}

		virtual void Detach()
		{
#if defined(V8_VERSION_121_PLUS)
			value->Buffer()->Detach(v8::Local<v8::Value>()).Check();
#elif defined(V8_ARRAY_BUFFER_USE_BACKING_STORE)
			value->Buffer()->Detach();
#else
			value->Buffer()->Neuter();
#endif
		}
	};

	class CJSFunctionV8 : public CJSValueV8Template<v8::Function, CJSFunction>
	{
	public:
		CJSFunctionV8()
		{
		}
		virtual ~CJSFunctionV8()
		{
			value.Clear();
		}

		virtual JSSmart<CJSValue> Call(CJSValue* recv, int argc, JSSmart<CJSValue> argv[])
		{
			CJSValueV8* _value = static_cast<CJSValueV8*>(recv);
			CJSValueV8* _return = new CJSValueV8();
			// A function that throws gives undefined; the caller's try/catch has the exception.
			_return->value = v8::Undefined(CV8Worker::GetCurrent());
			if (value.IsEmpty())
				return _return;
			v8::Local<v8::Value> result;
			if (0 == argc)
			{
				if (value->Call(V8ContextFirstArg _value->value, 0, NULL).ToLocal(&result))
					_return->value = result;
			}
			else
			{
				v8::Local<v8::Value>* args = new v8::Local<v8::Value>[argc];
				for (int i = 0; i < argc; ++i)
				{
					CJSValueV8* _value_arg = static_cast<CJSValueV8*>(argv[i].operator ->());
					args[i] = _value_arg->value;
				}
				if (value->Call(V8ContextFirstArg _value->value, argc, args).ToLocal(&result))
					_return->value = result;
				RELEASEARRAYOBJECTS(args);
			}
			return _return;
		}
	};

	template<typename V, typename B>
	JSSmart<CJSObject> CJSValueV8Template<V, B>::toObject()
	{
		CJSObjectV8* _value = new CJSObjectV8();
		// null and undefined, which a script may put where an object belongs,
		// give an empty object instead of ending the process.
		v8::Local<v8::Object> obj;
		if (value.IsEmpty() || value->IsNull() || value->IsUndefined() || !value->ToObject(V8ContextOneArg).ToLocal(&obj))
			obj = v8::Object::New(CV8Worker::GetCurrent());
		_value->value = obj;
		return _value;
	}

	template<typename V, typename B>
	JSSmart<CJSArray> CJSValueV8Template<V, B>::toArray()
	{
		// A value of another type, which a script may give, is an empty array.
		CJSArrayV8* _value = new CJSArrayV8();
		if (!value.IsEmpty() && value->IsArray())
			_value->value = v8::Local<v8::Array>::Cast(value);
		else
			_value->value = v8::Array::New(CV8Worker::GetCurrent(), 0);
		return _value;
	}

	template<typename V, typename B>
	JSSmart<CJSTypedArray> CJSValueV8Template<V, B>::toTypedArray()
	{
		// A value of another type, which a script may give, is an empty array.
		CJSTypedArrayV8* _value = new CJSTypedArrayV8();
		if (!value.IsEmpty() && value->IsTypedArray())
			_value->value = v8::Local<v8::Uint8Array>::Cast(value);
		else
			_value->value = v8::Uint8Array::New(v8::ArrayBuffer::New(CV8Worker::GetCurrent(), 0), 0, 0);
		return _value;
	}

	template<typename V, typename B>
	JSSmart<CJSFunction> CJSValueV8Template<V, B>::toFunction()
	{
		// A value of another type, which a script may give, stays empty, and
		// calling it gives undefined.
		CJSFunctionV8* _value = new CJSFunctionV8();
		if (!value.IsEmpty() && value->IsFunction())
			_value->value = v8::Local<v8::Function>::Cast(value);
		return _value;
	}
}

namespace NSJSBase
{
	// TRY - CATCH
	class CV8TryCatch : public CJSTryCatch
	{
	private:
		v8::TryCatch try_catch;

	public:
		CV8TryCatch() : CJSTryCatch(), try_catch(V8IsolateOneArg)
		{
		}
		CV8TryCatch(v8::Isolate* isolate) : CJSTryCatch(), try_catch(isolate)
		{
		}
		virtual ~CV8TryCatch()
		{
		}

	public:
		virtual bool Check()
		{
			if (try_catch.HasCaught())
			{
				int nLineNumber             = try_catch.Message()->GetLineNumber(V8ContextOneArg).V8ToChecked();

				JSSmart<CJSValueV8> _line = new CJSValueV8();
				_line->value = try_catch.Message()->GetSourceLine(V8ContextOneArg).ToLocalChecked();

				JSSmart<CJSValueV8> _exception = new CJSValueV8();
				_exception->value = try_catch.Message()->Get();

				std::string strCode        = _line->toStringA();
				std::string strException   = _exception->toStringA();

#if 1
				v8::Local<v8::Value> stack_trace_string;
				if (try_catch.StackTrace(V8ContextOneArg).ToLocal(&stack_trace_string) &&
						stack_trace_string->IsString() &&
						v8::Local<v8::String>::Cast(stack_trace_string)->Length() > 0)
				{
					v8::String::Utf8Value data(V8IsolateFirstArg stack_trace_string);
					if (NULL != *data)
					{
						std::string sStack((char*)(*data), data.length());
						std::cerr << sStack << std::endl;
					}
				}
#endif

#ifdef ANDROID_LOGS
				std::string sLog = "[JS (" + std::to_string(nLineNumber) + ")]: " + strCode + ", " + strException;
				LOGE("%s", sLog.c_str());
#endif
				return true;
			}
			return false;
		}
	};
}

namespace NSJSBase
{
	class CJSContextPrivate
	{
	public:
		v8::Isolate* m_isolate;
		std::stack<CJSLocalScope*> m_scope;

		v8::Persistent<v8::Context>     m_contextPersistent;
		v8::Local<v8::Context>			m_context;

		v8::StartupData m_startup_data;
		bool m_entered;

	public:
		CJSContextPrivate() : m_isolate(NULL)
		{
			m_startup_data.data = NULL;
			m_startup_data.raw_size = 0;
			m_entered = false;
		}

		void InsertToGlobal(const std::string& name, v8::FunctionCallback creator)
		{
			v8::Local<v8::FunctionTemplate> templ = v8::FunctionTemplate::New(m_isolate, creator);
			v8::MaybeLocal<v8::Function> oFuncMaybeLocal = templ->GetFunction(m_context);
			m_context->Global()->Set(m_context, CreateV8String(m_isolate, name.c_str()), oFuncMaybeLocal.ToLocalChecked());
		}

		~CJSContextPrivate()
		{
			if (m_startup_data.data)
				delete [] m_startup_data.data;
		}
	};

	// embed
	void CreateEmbedNativeObject(const v8::FunctionCallbackInfo<v8::Value>& args);
	void FreeNativeObject(const v8::FunctionCallbackInfo<v8::Value>& args);

	class CJSEmbedObjectAdapterV8Template : public CJSEmbedObjectAdapterBase
	{
	public:
		CJSEmbedObjectAdapterV8Template() = default;
		virtual ~CJSEmbedObjectAdapterV8Template() = default;

		virtual v8::Local<v8::ObjectTemplate> getTemplate(v8::Isolate* isolate) = 0;
	};
}

namespace NSJSBase
{
	class CJSEmbedObjectPrivate : public CJSEmbedObjectPrivateBase
	{
	public:
		v8::Persistent<v8::Object> handle;

	private:
		v8::Isolate* m_isolate = nullptr;
		CJSEmbedObject* m_native = nullptr;

		// All live embedded objects per isolate, so that the ones V8 never
		// collected can be destroyed on isolate disposal
		static std::mutex& registryMutex()
		{
			static std::mutex mutex;
			return mutex;
		}
		static std::map<v8::Isolate*, std::set<CJSEmbedObjectPrivate*>>& registry()
		{
			static std::map<v8::Isolate*, std::set<CJSEmbedObjectPrivate*>> objects;
			return objects;
		}

	public:
		CJSEmbedObjectPrivate(v8::Local<v8::Object> obj)
		{
			SetWeak(obj);
		}
		virtual ~CJSEmbedObjectPrivate()
		{
			ClearWeak();

			std::lock_guard<std::mutex> lock(registryMutex());
			auto it = registry().find(m_isolate);
			if (it != registry().end())
			{
				it->second.erase(this);
				if (it->second.empty())
					registry().erase(it);
			}
		}

	public:
		void SetWeak(v8::Local<v8::Object> obj)
		{
			CJSEmbedObject* pEmbedObject = (NSJSBase::CJSEmbedObject*)V8ExternalValue(GetEmbedField(obj));

			m_isolate = CV8Worker::GetCurrent();
			m_native = pEmbedObject;
			handle.Reset(m_isolate, obj);
			handle.SetWeak(pEmbedObject, EmbedObjectWeakCallback, v8::WeakCallbackType::kParameter);

			{
				std::lock_guard<std::mutex> lock(registryMutex());
				registry()[m_isolate].insert(this);
			}

			pEmbedObject->embed_native_internal = this;
		}
		void ClearWeak()
		{
			if (handle.IsEmpty())
				return;
			handle.ClearWeak();
			handle.Reset();
		}

		// destroys the native objects still alive in this isolate
		static void DestroyAll(v8::Isolate* isolate)
		{
			std::set<CJSEmbedObjectPrivate*> objects;
			{
				std::lock_guard<std::mutex> lock(registryMutex());
				auto it = registry().find(isolate);
				if (it == registry().end())
					return;
				objects.swap(it->second);
				registry().erase(it);
			}
			// deleting the native object deletes its CJSEmbedObjectPrivate too
			for (CJSEmbedObjectPrivate* pPrivate : objects)
				delete pPrivate->m_native;
		}

		static void EmbedObjectWeakCallback(const v8::WeakCallbackInfo<CJSEmbedObject>& data)
		{
			CJSEmbedObject* wrap = data.GetParameter();
			((CJSEmbedObjectPrivate*)wrap->embed_native_internal)->handle.Reset();
			delete wrap;
		}

		static void CreateWeaker(v8::Local<v8::Object> obj)
		{
			new CJSEmbedObjectPrivate(obj);
		}
	};
}

namespace NSV8Objects
{
	static void Template_Set(v8::Local<v8::ObjectTemplate>& obj, const char* name, v8::FunctionCallback callback)
	{
		v8::Isolate* current = CV8Worker::GetCurrent();
		obj->Set(CreateV8String(current, name), v8::FunctionTemplate::New(current, callback));
	}
}

inline NSJSBase::CJSEmbedObject* unwrap_native(const v8::Local<v8::Object>& value)
{
	return GetEmbedObjectOf(value);
}

inline NSJSBase::CJSEmbedObject* unwrap_native2(const v8::Local<v8::Value>& value)
{
	if (value.IsEmpty() || !value->IsObject())
		return NULL;
	return GetEmbedObjectOf(value.As<v8::Object>());
}

inline JSSmart<NSJSBase::CJSValue> js_value(const v8::Local<v8::Value>& value)
{
	return new NSJSBase::CJSValueV8(value);
}
inline JSSmart<NSJSBase::CJSValue> js_object(const v8::Local<v8::Object>& value)
{
	NSJSBase::CJSObjectV8* _ret = new NSJSBase::CJSObjectV8();
	_ret->value = value;
	return _ret;
}
inline void js_return(const v8::FunctionCallbackInfo<v8::Value>& args, JSSmart<NSJSBase::CJSValue>& value)
{
	if (value.is_init())
	{
		NSJSBase::CJSValueV8* _value = (NSJSBase::CJSValueV8*)(value.operator ->());
		args.GetReturnValue().Set(_value->value);
	}
}
inline void js_return(const v8::PropertyCallbackInfo<v8::Value>& info, JSSmart<NSJSBase::CJSValue>& value)
{
	if (value.is_init())
	{
		NSJSBase::CJSValueV8* _value = (NSJSBase::CJSValueV8*)(value.operator ->());
		info.GetReturnValue().Set(_value->value);
	}
}

#define PROPERTY_GET(NAME, NAME_EMBED)                                                      \
	void NAME(v8::Local<v8::Name> _name, const v8::PropertyCallbackInfo<v8::Value>& info)   \
{                                                                                           \
	CURRENTWRAPPER* _this = dynamic_cast<CURRENTWRAPPER*>(unwrap_native(info.HolderV2()));  \
	if (!_this) return;                                                                     \
	JSSmart<CJSValue> ret = _this->NAME_EMBED();                                            \
	js_return(info, ret);                                                                   \
	}

#define FUNCTION_WRAPPER_V8_0(NAME, NAME_EMBED)                                             \
	void NAME(const v8::FunctionCallbackInfo<v8::Value>& args)                              \
{                                                                                           \
	CURRENTWRAPPER* _this = dynamic_cast<CURRENTWRAPPER*>(unwrap_native(args.This()));    \
	if (!_this) return;                                                                     \
	JSSmart<CJSValue> ret = _this->NAME_EMBED();                                            \
	js_return(args, ret);                                                                   \
	}

#define FUNCTION_WRAPPER_V8(NAME, NAME_EMBED) FUNCTION_WRAPPER_V8_0(NAME, NAME_EMBED)

#define FUNCTION_WRAPPER_V8_1(NAME, NAME_EMBED)                                             \
	void NAME(const v8::FunctionCallbackInfo<v8::Value>& args)                              \
{                                                                                           \
	CURRENTWRAPPER* _this = dynamic_cast<CURRENTWRAPPER*>(unwrap_native(args.This()));    \
	if (!_this) return;                                                                     \
	JSSmart<CJSValue> ret = _this->NAME_EMBED(js_value(args[0]));                           \
	js_return(args, ret);                                                                   \
	}
#define FUNCTION_WRAPPER_V8_2(NAME, NAME_EMBED)                                             \
	void NAME(const v8::FunctionCallbackInfo<v8::Value>& args)                              \
{                                                                                           \
	CURRENTWRAPPER* _this = dynamic_cast<CURRENTWRAPPER*>(unwrap_native(args.This()));    \
	if (!_this) return;                                                                     \
	JSSmart<CJSValue> ret = _this->NAME_EMBED(js_value(args[0]), js_value(args[1]));        \
	js_return(args, ret);                                                                   \
	}
#define FUNCTION_WRAPPER_V8_3(NAME, NAME_EMBED)                                                             \
	void NAME(const v8::FunctionCallbackInfo<v8::Value>& args)                                              \
{                                                                                                           \
	CURRENTWRAPPER* _this = dynamic_cast<CURRENTWRAPPER*>(unwrap_native(args.This()));                    \
	if (!_this) return;                                                                                     \
	JSSmart<CJSValue> ret = _this->NAME_EMBED(js_value(args[0]), js_value(args[1]), js_value(args[2]));     \
	js_return(args, ret);                                                                                   \
	}
#define FUNCTION_WRAPPER_V8_4(NAME, NAME_EMBED)                                                                             \
	void NAME(const v8::FunctionCallbackInfo<v8::Value>& args)                                                              \
{                                                                                                                           \
	CURRENTWRAPPER* _this = dynamic_cast<CURRENTWRAPPER*>(unwrap_native(args.This()));                                    \
	if (!_this) return;                                                                                                     \
	JSSmart<CJSValue> ret = _this->NAME_EMBED(js_value(args[0]), js_value(args[1]), js_value(args[2]), js_value(args[3]));  \
	js_return(args, ret);                                                                                                   \
	}
#define FUNCTION_WRAPPER_V8_5(NAME, NAME_EMBED)                                                                                                 \
	void NAME(const v8::FunctionCallbackInfo<v8::Value>& args)                                                                                  \
{                                                                                                                                               \
	CURRENTWRAPPER* _this = dynamic_cast<CURRENTWRAPPER*>(unwrap_native(args.This()));                                                        \
	if (!_this) return;                                                                                                                         \
	JSSmart<CJSValue> ret = _this->NAME_EMBED(js_value(args[0]), js_value(args[1]), js_value(args[2]), js_value(args[3]), js_value(args[4]));   \
	js_return(args, ret);                                                                                                                       \
	}
#define FUNCTION_WRAPPER_V8_6(NAME, NAME_EMBED)                                                                                                                    \
	void NAME(const v8::FunctionCallbackInfo<v8::Value>& args)                                                                                                     \
{                                                                                                                                                                  \
	CURRENTWRAPPER* _this = dynamic_cast<CURRENTWRAPPER*>(unwrap_native(args.This()));                                                                           \
	if (!_this) return;                                                                                                                                            \
	JSSmart<CJSValue> ret = _this->NAME_EMBED(js_value(args[0]), js_value(args[1]), js_value(args[2]), js_value(args[3]), js_value(args[4]), js_value(args[5]));   \
	js_return(args, ret);                                                                                                                                          \
	}
#define FUNCTION_WRAPPER_V8_7(NAME, NAME_EMBED)                                                                                                 \
	void NAME(const v8::FunctionCallbackInfo<v8::Value>& args)                                                                                  \
{                                                                                                                                               \
	CURRENTWRAPPER* _this = dynamic_cast<CURRENTWRAPPER*>(unwrap_native(args.This()));                                                        \
	if (!_this) return;                                                                                                                         \
	JSSmart<CJSValue> ret = _this->NAME_EMBED(js_value(args[0]), js_value(args[1]), js_value(args[2]), js_value(args[3]), js_value(args[4]),    \
	js_value(args[5]), js_value(args[6]));                                                                                                      \
	js_return(args, ret);                                                                                                                       \
	}
#define FUNCTION_WRAPPER_V8_8(NAME, NAME_EMBED)                                                                                                 \
	void NAME(const v8::FunctionCallbackInfo<v8::Value>& args)                                                                                  \
{                                                                                                                                               \
	CURRENTWRAPPER* _this = dynamic_cast<CURRENTWRAPPER*>(unwrap_native(args.This()));                                                        \
	if (!_this) return;                                                                                                                         \
	JSSmart<CJSValue> ret = _this->NAME_EMBED(js_value(args[0]), js_value(args[1]), js_value(args[2]), js_value(args[3]), js_value(args[4]),    \
	js_value(args[5]), js_value(args[6]), js_value(args[7]));                                                                                   \
	js_return(args, ret);                                                                                                                       \
	}
#define FUNCTION_WRAPPER_V8_9(NAME, NAME_EMBED)                                                                                                 \
	void NAME(const v8::FunctionCallbackInfo<v8::Value>& args)                                                                                  \
{                                                                                                                                               \
	CURRENTWRAPPER* _this = dynamic_cast<CURRENTWRAPPER*>(unwrap_native(args.This()));                                                        \
	if (!_this) return;                                                                                                                         \
	JSSmart<CJSValue> ret = _this->NAME_EMBED(js_value(args[0]), js_value(args[1]), js_value(args[2]), js_value(args[3]), js_value(args[4]),    \
	js_value(args[5]), js_value(args[6]), js_value(args[7]), js_value(args[8]));                                                                \
	js_return(args, ret);                                                                                                                       \
	}
#define FUNCTION_WRAPPER_V8_10(NAME, NAME_EMBED)                                                                                                                \
	void NAME(const v8::FunctionCallbackInfo<v8::Value>& args)                                                                                                  \
{                                                                                                                                                               \
	CURRENTWRAPPER* _this = dynamic_cast<CURRENTWRAPPER*>(unwrap_native(args.This()));                                                                        \
	if (!_this) return;                                                                                                                                         \
	JSSmart<CJSValue> ret = _this->NAME_EMBED(js_value(args[0]), js_value(args[1]), js_value(args[2]), js_value(args[3]), js_value(args[4]), js_value(args[5]), \
	js_value(args[6]), js_value(args[7]), js_value(args[8]), js_value(args[9]));                                                                                \
	js_return(args, ret);                                                                                                                                       \
	}
#define FUNCTION_WRAPPER_V8_13(NAME, NAME_EMBED)                                                                                                                \
	void NAME(const v8::FunctionCallbackInfo<v8::Value>& args)                                                                                                  \
{                                                                                                                                                               \
	CURRENTWRAPPER* _this = dynamic_cast<CURRENTWRAPPER*>(unwrap_native(args.This()));                                                                        \
	if (!_this) return;                                                                                                                                         \
	JSSmart<CJSValue> ret = _this->NAME_EMBED(js_value(args[0]), js_value(args[1]), js_value(args[2]), js_value(args[3]), js_value(args[4]), js_value(args[5]), \
	js_value(args[6]), js_value(args[7]), js_value(args[8]), js_value(args[9]), js_value(args[10]), js_value(args[11]),                                         \
	js_value(args[12]));                                                                                                                                        \
	js_return(args, ret);                                                                                                                                       \
	}

#endif // _BUILD_NATIVE_CONTROL_V8_BASE_H_
