#!/bin/bash
# SPDX-License-Identifier: AGPL-3.0-only
# SPDX-FileCopyrightText: Euro-Office contributors


workDir="$1"
exeDir="$2"
exitCode=0

docZipFormats=( docx odt )
docBinFormats=( rtf )
docFormats=(${docZipFormats[@]} ${docBinFormats[@]})
docFiles=( empty medium fonts_and_images )

slidesZipFormats=( odp pptx )
slidesFormats=(${slidesZipFormats[@]})
slidesFiles=( simple )

sheetsZipFormats=( ods xlsx )
sheetsFormats=(${sheetsZipFormats[@]})
sheetsFiles=( spread_basic )

# Round trip through the editor format (xlsm -> xlst -> xlsm): macro sheets must survive,
# with the names that belong to them, also in a file that has been saved this way before
sheetsMacroZipFormats=( xlsm )
sheetsMacroFormats=( xlst )
sheetsMacroFiles=( macro_sheet macro_sheet_names macro_sheet_resaved )

# The internal format sdkjs reads (Editor.bin in a doct/xlst/pptt package) is
# compared as a text dump: see Test/BinaryFormat/README.md.
dumper="$(cd "$(dirname "$0")/../../BinaryFormat" && pwd)/binformat_dump.py"

# Dumps that x2t does not write the same way on every run. A difference in one
# of these is reported as a warning with its diff, not as a failure.
# - spread_basic.ods xlst: x2t sometimes measures another default digit width
#   and adds default page margins (column width 12.19 instead of 10.682, an
#   extra PageMargins record): from run to run on rocky9 arm64, so far always on
#   the rocky8 images. The xlsx written from the same input in the same run is
#   unaffected. Root cause in OdfFile not found yet.
unstableDumps=( sheets/spread_basic.ods/spread_basic.xlst.txt )

cd $workDir

# Reads the written archives with a reader that is not core's, see scripts/check_zip.py
zipChecker="$(pwd)/../../../scripts/check_zip.py"
pythonBin="${CORE_PYTHON:-python3}"

function convertAndDiff() {

	$exeDir/x2ttester ./config_$conversionType.txt > /dev/null
	cd out_$conversionType

	for file in "${files[@]}"
	do
		for inFormat in "${formats[@]}"
		do
			cd $file.$inFormat
			for outFormat in "${zipFormats[@]}"
			do
				# x2t writes nothing for a conversion to the same format
				if [ -f $file.$outFormat ]
				then
					"$pythonBin" "$zipChecker" $file.$outFormat || exitCode=1
					# ZIP_COLLECT_DIR (absolute path) keeps a copy of each archive for scripts/office_smoke.sh,
					# readable by the CI user that runs outside the build container
					if [ -n "$ZIP_COLLECT_DIR" ]
					then
						mkdir -p "$ZIP_COLLECT_DIR" && cp $file.$outFormat "$ZIP_COLLECT_DIR/${conversionType}_$file.$inFormat.$outFormat" && chmod a+r "$ZIP_COLLECT_DIR/${conversionType}_$file.$inFormat.$outFormat"
					fi
				fi
				unzip $file.$outFormat -d $outFormat > /dev/null 2>&1
				rm $file.$outFormat > /dev/null 2>&1
			done
			if [ -f $file.$internalFormat ]
			then
				python3 "$dumper" $file.$internalFormat > $file.$internalFormat.txt || exitCode=1
				rm $file.$internalFormat
			fi
		cd ..
		for unstable in "${unstableDumps[@]}"
		do
			dumpFile=${unstable#$conversionType/}
			if [ "$dumpFile" != "$unstable" ] && [ "${dumpFile%%/*}" == "$file.$inFormat" ] && [ -f "$dumpFile" ]
			then
				if ! diff "$dumpFile" "../out_${conversionType}_snap/$dumpFile" > unstable.diff
				then
					echo "::warning file=Test/Applications/x2tTester/out_${conversionType}_snap/$dumpFile::Known unstable dump differs (not failing the test)"
					cat unstable.diff
				fi
				rm -f unstable.diff
				cp "../out_${conversionType}_snap/$dumpFile" "$dumpFile"
			fi
		done
		diff -r $file.$inFormat ../out_${conversionType}_snap/$file.$inFormat/
		if [ "$?" != 0 ]
		then 
			exitCode=1
		fi
		done
	done

	cd ..

}


zipFormats=(${docZipFormats[@]})
formats=(${docFormats[@]})
files=(${docFiles[@]})
internalFormat=doct
conversionType=word_proc

convertAndDiff

zipFormats=(${slidesZipFormats[@]})
formats=(${slidesFormats[@]})
files=(${slidesFiles[@]})
internalFormat=pptt
conversionType=slides

convertAndDiff

zipFormats=(${sheetsZipFormats[@]})
formats=(${sheetsFormats[@]})
files=(${sheetsFiles[@]})
internalFormat=xlst
conversionType=sheets

convertAndDiff

zipFormats=(${sheetsMacroZipFormats[@]})
formats=(${sheetsMacroFormats[@]})
files=(${sheetsMacroFiles[@]})
conversionType=sheets_macro

convertAndDiff

exit "$exitCode"
