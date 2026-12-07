//BOOST
#include <boost/program_options.hpp>

//EPG
#include <epg/Context.h>
#include <epg/log/EpgLogger.h>
#include <epg/log/ShapeLogger.h>
#include <epg/tools/TimeTools.h>
#include <epg/params/tools/loadParameters.h>

//OME2
#include <ome2/utils/setTableName.h>

//APP
#include <app/params/ThemeParameters.h>
#include <app/calcul/RemoveOutOfUpAreaOp.h>
#include <app/calcul/UpAreaCreationOp.h>
#include <app/calcul/UpAreaExtractionOp.h>


namespace po = boost::program_options;
using namespace app;

int main(int argc, char *argv[])
{
    const std::string creationOp = "create";
    const std::string extractionOp = "extract";

    // ign::geometry::PrecisionModel::SetDefaultPrecisionModel(ign::geometry::PrecisionModel(ign::geometry::PrecisionModel::FIXED, 1.0e5, 1.0e7) );
    epg::Context* context = epg::ContextS::getInstance();
	std::string     logDirectory = "";
	std::string     epgParametersFile = "";
	std::string     themeParametersFile = "";
	std::string     countryCode = "";
    std::string     neighborCountryCode = "";
	std::string     operation = "";
	std::string     theme = "";
	std::string     table = "";
    bool            extractFromRef = false;
	bool            withIds = true;
	bool            reset = true;
	bool            verbose = true;

    po::options_description desc("Allowed options");
    desc.add_options()
        ("help", "produce help message")
        ("c" , po::value< std::string >(&epgParametersFile)     , "conf file" )
        ("T" , po::value< std::string >(&theme)                 , "theme" )
        ("t" , po::value< std::string >(&table)                 , "table" )
        ("ncc" , po::value< std::string >(&neighborCountryCode) , "neighbor country code" )
        ("op" , po::value< std::string >(&operation)            , "operation" )
        ("ref", "extract to reference table" )
        ("no_reset", "do not empty target table before to fill it" )
        ("without_ids", "do not fill de _ids table" )
    ;

    //main log
    std::string     logFileName = "log.txt";
    std::ofstream   logFile( logFileName.c_str() ) ;

    logFile << "[START] " << epg::tools::TimeTools::getTime() << std::endl;

    int returnValue = 0;
    try{

         po::parsed_options parsed = po::command_line_parser(argc, argv)
                                    .options(desc)
                                    .allow_unregistered()
                                    .run();

        po::variables_map vm;

        po::store( parsed, vm );
        po::notify( vm );

        if ( vm.count( "help" ) ) {
            std::cout << desc << std::endl;
            return 1;
        }
        
        // Récupérer les arguments libres (non reconnus)
        std::vector<std::string> countries = po::collect_unrecognized(parsed.options, po::include_positional);

        if ( countries.size() != 1 ) {
            std::string mError = "specify one and only one country code";
            IGN_THROW_EXCEPTION(mError);
        }
        countryCode = countries.front();
        
        if( table == "" )
            IGN_THROW_EXCEPTION("table name not defined");
        if( operation != creationOp && operation != extractionOp )
            IGN_THROW_EXCEPTION("unknown operation "+operation);

        extractFromRef = vm.count( "ref" );
        reset = !vm.count( "no_reset" );
        withIds = !vm.count( "without_ids" );

        //parametres EPG
		context->loadEpgParameters( epgParametersFile );

        //Initialisation du log de prod
        logDirectory = context->getConfigParameters().getValue( LOG_DIRECTORY ).toString();

        //test si le dossier de log existe sinon le creer
        boost::filesystem::path logDir(logDirectory);
        if (!boost::filesystem::is_directory(logDir))
        {
            if (!boost::filesystem::create_directory(logDir))
            {
                std::string mError = "le dossier " + logDirectory + " ne peut être cree";
                IGN_THROW_EXCEPTION(mError);
            }
        }

        //repertoire de travail
        context->setLogDirectory( logDirectory );

        //epg logger
        epg::log::EpgLogger* logger = epg::log::EpgLoggerS::getInstance();
        // logger->setProdOfstream( logDirectory+"/au_merging.log" );
        logger->setDevOfstream( context->getLogDirectory()+"/up_area_tools.log" );

		//theme parameters
		themeParametersFile = context->getConfigParameters().getValue(THEME_PARAMETER_FILE).toString();
		app::params::ThemeParameters* themeParameters = app::params::ThemeParametersS::getInstance();
        epg::params::tools::loadParams(*themeParameters, themeParametersFile, theme);

        //info de connection db
        context->loadEpgParameters( themeParameters->getValue(DB_CONF_FILE).toString() );

        //shape logger
        epg::log::ShapeLogger* shapeLogger = epg::log::ShapeLoggerS::getInstance();
	    shapeLogger->setDataDirectory( context->getLogDirectory()+"/shape" );

        //--
        std::string suffixSource = extractFromRef ? themeParameters->getValue(TABLE_RF_SUFFIX).toString() : "";
        themeParameters->setParameter(TABLE_SOURCE_SUFFIX, ign::data::String(suffixSource));

        //set BDD search path
        context->getDataBaseManager().setSearchPath(themeParameters->getValue(SCHEMA_WK).toString()); /*confirmer la creation de la table _up_area dans le schema WORK*/
        std::string schemaSource = extractFromRef ? themeParameters->getValue(SCHEMA_RF).toString() : themeParameters->getValue(SCHEMA_TH).toString();
        context->getDataBaseManager().addSchemaToSearchPath(schemaSource);
        ome2::utils::setTableName<epg::params::EpgParametersS>(TARGET_BOUNDARY_TABLE);

		logger->log(epg::log::INFO, "[START UP AREA TOOLS PROCESS ] " + epg::tools::TimeTools::getTime());
        
        //lancement du traitement
        if(operation == creationOp) {
            app::calcul::UpAreaCreationOp::Compute(table, countryCode, verbose);
        }
        else if(operation == extractionOp) {
            app::calcul::UpAreaExtractionOp::Compute(
                table,
                countryCode,
                neighborCountryCode,
                withIds,
                reset,
                verbose
            );
        }

		logger->log(epg::log::INFO, "[END UP AREA TOOLS PROCESS ] " + epg::tools::TimeTools::getTime());
	
    }
    catch( ign::Exception &e )
    {
        std::cerr<< e.diagnostic() << std::endl;
        epg::log::EpgLoggerS::getInstance()->log( epg::log::ERROR, std::string(e.diagnostic()));
        logFile << e.diagnostic() << std::endl;
        returnValue = 1;
    }
    catch( std::exception &e )
    {
        std::cerr << e.what() << std::endl;
        epg::log::EpgLoggerS::getInstance()->log( epg::log::ERROR, std::string(e.what()));
        logFile << e.what() << std::endl;
        returnValue = 1;
    }

    logFile << "[END] " << epg::tools::TimeTools::getTime() << std::endl;

    epg::ContextS::kill();
    epg::log::EpgLoggerS::kill();
    epg::log::ShapeLoggerS::kill();
    epg::params::EpgParametersS::kill();
    app::params::ThemeParametersS::kill();
    
    logFile.close();

    return returnValue ;
}