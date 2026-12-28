-- ArchicadToKeynote.applescript
-- Converts a folder of published Archicad PDFs into an editable Keynote presentation.
-- Zero external dependencies (no Python / Xcode Command Line Tools required).

on run argv
	if (count of argv) > 0 then
		set folderPath to item 1 of argv
		my processPdfFolderPath(folderPath)
	else
		set chosenFolder to choose folder with prompt "Select the folder containing published Archicad PDFs:"
		my processPdfFolderPath(POSIX path of chosenFolder)
	end if
end run

on open droppedItems
	repeat with anItem in droppedItems
		set itemInfo to info for anItem
		if folder of itemInfo then
			my processPdfFolderPath(POSIX path of anItem)
		end if
	end repeat
end open

on basenameWithoutPdf(posixPath)
	set oldDelims to AppleScript's text item delimiters
	set AppleScript's text item delimiters to "/"
	set pathParts to text items of posixPath
	set fileName to item -1 of pathParts
	if (count of fileName) > 4 then
		set ext to text -4 thru -1 of fileName
		if ext is ".pdf" or ext is ".PDF" then
			set fileName to text 1 thru -5 of fileName
		end if
	end if
	set AppleScript's text item delimiters to "_"
	set nameParts to text items of fileName
	set AppleScript's text item delimiters to " "
	set cleanName to nameParts as text
	set AppleScript's text item delimiters to oldDelims
	return cleanName
end basenameWithoutPdf

on processPdfFolderPath(folderPosix)
	-- Normalize trailing slash so `find` never produces double slashes (//)
	if folderPosix ends with "/" and (count of folderPosix) > 1 then
		set folderPosix to text 1 thru -2 of folderPosix
	end if
	
	set pdfListText to do shell script "/usr/bin/find " & quoted form of folderPosix & " -type f -iname '*.pdf' ! -name '.*' | /usr/bin/sed 's://*:/:g' | /usr/bin/sort -f"
	
	if pdfListText is "" then
		error "No PDF files were found in: " & folderPosix
	end if
	
	-- `paragraphs of` handles CR (\r) returned by `do shell script`, LF (\n), and CRLF (\r\n).
	set rawLines to paragraphs of pdfListText
	
	-- Pre-resolve all POSIX paths to aliases OUTSIDE `tell application "Keynote"`
	-- so AppleScript never hits a Keynote-context file coercion error.
	set pdfItems to {}
	repeat with lineItem in rawLines
		set pStr to lineItem as text
		if pStr starts with "/" then
			try
				set pdfAlias to (POSIX file pStr) as alias
				set pdfTitle to my basenameWithoutPdf(pStr)
				set end of pdfItems to {pdfAlias, pdfTitle}
			end try
		end if
	end repeat
	
	if (count of pdfItems) is 0 then
		error "Could not access any PDF files in: " & folderPosix
	end if
	
	tell application "Keynote"
		activate
		set newDoc to missing value
		try
			set newDoc to make new document with properties {document theme:theme "Basic White", width:1920, height:1080}
		on error
			try
				set newDoc to make new document with properties {document theme:theme "White", width:1920, height:1080}
			on error
				set newDoc to make new document with properties {width:1920, height:1080}
			end try
		end try
		
		tell newDoc
			set blankMaster to missing value
			try
				set blankMaster to master slide "Blank"
			on error
				try
					set blankMaster to last master slide
				end try
			end try
			
			set isFirstSlide to true
			set slidesAdded to 0
			
			repeat with entry in pdfItems
				set pdfAlias to item 1 of entry
				set rawName to item 2 of entry
				
				if isFirstSlide then
					set targetSlide to current slide
					if blankMaster is not missing value then
						try
							set base slide of targetSlide to blankMaster
						end try
					end if
					try
						delete every iWork item of targetSlide
					end try
					set isFirstSlide to false
				else
					try
						if blankMaster is not missing value then
							set targetSlide to make new slide at end of slides with properties {base slide:blankMaster}
						else
							set targetSlide to make new slide at end of slides
						end if
					on error
						set targetSlide to make new slide at end of slides
					end try
				end if
				
				tell targetSlide
					-- Unlocked, editable title text box at top-left
					try
						set titleBox to make new text item with properties {object text:rawName}
						try
							set position of titleBox to {64, 28}
						end try
						try
							set width of titleBox to 1792
						end try
						try
							set height of titleBox to 56
						end try
						try
							set font of object text of titleBox to "Helvetica Neue"
							set size of object text of titleBox to 26
						end try
						try
							set locked of titleBox to false
						end try
					end try
					
					-- Unlocked, freely movable/resizable/croppable PDF drawing
					set imgItem to make new image with properties {file:pdfAlias}
					try
						set locked of imgItem to false
					end try
					try
						set imgW to width of imgItem
						set imgH to height of imgItem
						if imgW > 0 and imgH > 0 then
							set maxW to 1792
							set maxH to 920
							set scaleW to maxW / imgW
							set scaleH to maxH / imgH
							if scaleW < scaleH then
								set fitScale to scaleW
							else
								set fitScale to scaleH
							end if
							set newW to round (imgW * fitScale)
							set newH to round (imgH * fitScale)
							set width of imgItem to newW
							set height of imgItem to newH
							set position of imgItem to {(1920 - newW) / 2, 100 + ((maxH - newH) / 2)}
						end if
					end try
				end tell
				
				set slidesAdded to slidesAdded + 1
			end repeat
			
			if slidesAdded > 0 then
				try
					set current slide to slide 1
				end try
			end if
		end tell
	end tell
end processPdfFolderPath
